#include "solver/lp/ray.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "core/options/options.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/vector/norm.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::solver::lp
{

namespace
{

using linalg::Pattern;
using linalg::Report;
using nlp::Openings;

struct Diagonals
{
    Real columns;
    Real rows;
};

struct System
{
    Pattern pattern;
    std::vector<Real> values;
    linalg::Block side;
};

Pattern pattern_of(const Openings &openings)
{
    const Index open = to_index(openings.columns.size());
    const Index size = open + openings.pattern.height();
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    for (Index k = 0; k < size; ++k)
    {
        rows.push_back(k);
        if (k < open)
        {
            for (const Index row : openings.pattern.column(openings.columns[to_size(k)].column))
            {
                rows.push_back(open + row);
            }
        }
        starts.push_back(to_offset(rows.size()));
    }
    return {size, std::move(starts), std::move(rows)};
}

void weigh(const Openings &openings, Index column, std::span<Real> products)
{
    const std::span<const Index> rows = openings.pattern.column(column);
    const std::size_t start = to_size(openings.pattern.starts()[to_size(column)]);
    const std::span<const Real> slopes = openings.jacobian.subspan(start, rows.size());
    for (std::size_t p = 0; p < rows.size(); ++p)
    {
        products[p] = slopes[p] * std::abs(openings.rows[to_size(rows[p])]);
    }
}

Real shift_of(const Pattern &pattern, const Tolerances &tolerances) noexcept
{
    const Real zero = tolerances.threshold<Option::PivotThresholdSmall>();
    return 2.0 * (zero + Tolerances::compounded(pattern.entries()));
}

std::ptrdiff_t reached_of(const Openings &openings)
{
    std::vector<bool> reached(openings.rows.size());
    for (const nlp::Opening &opening : openings.columns)
    {
        for (const Index row : openings.pattern.column(opening.column))
        {
            reached[to_size(row)] = !is_zero(openings.rows[to_size(row)]);
        }
    }
    return std::ranges::count(reached, true);
}

Diagonals diagonals_of(const Openings &openings, Real shift)
{
    if (std::ssize(openings.columns) > reached_of(openings))
    {
        return {.columns = 1.0, .rows = shift};
    }
    return {.columns = shift, .rows = 1.0};
}

std::optional<System> system_of(const Openings &openings, const Tolerances &tolerances)
{
    Pattern pattern = pattern_of(openings);
    const Diagonals diagonals = diagonals_of(openings, shift_of(pattern, tolerances));
    std::vector<Real> values(to_size(pattern.entries()), diagonals.rows);
    linalg::Block side(pattern.size(), 1);
    for (std::size_t k = 0; k < openings.columns.size(); ++k)
    {
        const auto [column, excess] = openings.columns[k];
        const std::size_t diagonal = to_size(pattern.starts()[k]);
        const std::size_t height = openings.pattern.column(column).size();
        const std::span<Real> products = std::span(values).subspan(diagonal + 1, height);
        weigh(openings, column, products);
        values[diagonal] = -diagonals.columns;
        const Real largest = linalg::infinity_norm(products);
        if (is_zero(excess) && is_zero(largest))
        {
            continue;
        }
        if (!std::isnormal(largest))
        {
            return std::nullopt;
        }
        for (Real &product : products)
        {
            product /= largest;
        }
        side.at(to_index(k), 0) = excess / largest;
    }
    return System{.pattern = std::move(pattern),
                  .values = std::move(values),
                  .side = std::move(side)};
}

std::vector<std::int8_t> signs_of(const Openings &openings, const Pattern &pattern)
{
    std::vector<std::int8_t> signs(to_size(pattern.size()), std::int8_t{1});
    std::ranges::fill(std::span(signs).first(openings.columns.size()), std::int8_t{-1});
    return signs;
}

std::vector<Real> candidate_of(std::span<const Real> rows,
                               std::span<const Real> steps,
                               Real resolution)
{
    std::vector<Real> candidate(rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const Real share = 1.0 + std::copysign(1.0, rows[i]) * steps[i];
        candidate[i] = share > resolution ? rows[i] * share : 0.0;
    }
    return candidate;
}

}

std::optional<std::vector<Real>> corrected(const Openings &openings,
                                           linalg::LinearSolver &solver,
                                           const Tolerances &tolerances,
                                           const Deadline &deadline,
                                           Timing timing)
{
    const std::size_t open = openings.columns.size();
    if (open == 0 || deadline.reached())
    {
        return std::nullopt;
    }
    const Timer timer(timing.stream, timing.tree, kSolver, "correct");
    std::optional<System> system = system_of(openings, tolerances);
    if (!system)
    {
        return std::nullopt;
    }
    const std::vector<std::int8_t> signs = signs_of(openings, system->pattern);
    solver.analyse(system->pattern, {.signs = signs}, timing);
    const Report &report = solver.factor(system->values, timing, &deadline);
    if (report.claim == Report::Claim::None || !report.zeros.empty())
    {
        return std::nullopt;
    }
    solver.solve(linalg::Part::All, system->side, timing);
    return candidate_of(openings.rows,
                        system->side.column(0).subspan(open),
                        shift_of(system->pattern, tolerances));
}

}
