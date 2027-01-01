#include "relax/quadratic.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "expr/forms/terms.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

namespace biyos::relax
{

namespace
{

constexpr Real kUnderflow = 19.0;
constexpr int kTrials = 2;

struct Entry
{
    Index column;
    Index row;
    Real value;
};

struct Hessian
{
    linalg::Pattern pattern;
    std::vector<Real> values;
};

bool before(const Entry &left, const Entry &right) noexcept
{
    return std::tie(left.column, left.row) < std::tie(right.column, right.row);
}

std::vector<Index> variables_of(std::span<const QuadraticTerm> terms)
{
    std::vector<Index> variables;
    variables.reserve(2 * terms.size());
    for (const QuadraticTerm &term : terms)
    {
        variables.push_back(term.row);
        variables.push_back(term.column);
    }
    std::ranges::sort(variables);
    const auto repeated = std::ranges::unique(variables);
    variables.erase(repeated.begin(), repeated.end());
    return variables;
}

Index position_of(std::span<const Index> variables, Index variable) noexcept
{
    const auto found = std::ranges::lower_bound(variables, variable);
    return to_index(static_cast<std::size_t>(found - variables.begin()));
}

Entry entry_of(std::span<const Index> variables, const QuadraticTerm &term) noexcept
{
    const Index column = position_of(variables, term.row);
    const Index row = position_of(variables, term.column);
    const Real value = row == column ? 2.0 * term.coefficient : term.coefficient;
    return {.column = column, .row = row, .value = value};
}

std::vector<Entry> entries_of(std::span<const QuadraticTerm> terms,
                              std::span<const Index> variables)
{
    std::vector<Entry> entries;
    entries.reserve(terms.size());
    for (const QuadraticTerm &term : terms)
    {
        entries.push_back(entry_of(variables, term));
    }
    std::ranges::sort(entries, before);
    return entries;
}

bool canonical(std::span<const Entry> entries, Index size)
{
    const auto repeated = [](const Entry &a, const Entry &b) { return !before(a, b); };
    const auto swapped = [](const Entry &entry) { return entry.row < entry.column; };
    const auto square = [](const Entry &entry) { return entry.row == entry.column; };
    if (std::ranges::adjacent_find(entries, repeated) != entries.end())
    {
        return false;
    }
    return std::ranges::none_of(entries, swapped) && std::ranges::count_if(entries, square) == size;
}

Hessian hessian_of(std::span<const Entry> entries, Index size)
{
    std::vector<Offset> starts(to_size(size) + 1, 0);
    std::vector<Index> rows;
    std::vector<Real> values;
    rows.reserve(entries.size());
    values.reserve(entries.size());
    for (const Entry &entry : entries)
    {
        rows.push_back(entry.row);
        values.push_back(entry.value);
        starts[to_size(entry.column) + 1] = to_offset(rows.size());
    }
    return {.pattern = linalg::Pattern(size, std::move(starts), std::move(rows)),
            .values = std::move(values)};
}

std::size_t square_of(const Hessian &hessian, Index j) noexcept
{
    return to_size(hessian.pattern.starts()[to_size(j)]);
}

Real diagonal(const Hessian &hessian, Index j) noexcept
{
    return hessian.values[square_of(hessian, j)];
}

int sign_of(const Hessian &hessian)
{
    const int sign = diagonal(hessian, 0) > 0.0 ? 1 : -1;
    for (Index j = 0; j < hessian.pattern.size(); ++j)
    {
        if (!(sign * diagonal(hessian, j) > 0.0))
        {
            return 0;
        }
    }
    return sign;
}

int exponent_of(Real diagonal)
{
    int exponent = 0;
    static_cast<void>(std::frexp(diagonal, &exponent));
    return exponent / 2 + (exponent % 2 > 0 ? 1 : 0);
}

bool scale(Hessian &hessian, int sign)
{
    const Index size = hessian.pattern.size();
    std::vector<int> exponents(to_size(size));
    for (Index j = 0; j < size; ++j)
    {
        exponents[to_size(j)] = exponent_of(sign * diagonal(hessian, j));
    }
    const std::span<const Offset> starts = hessian.pattern.starts();
    const std::span<const Index> rows = hessian.pattern.rows();
    for (Index j = 0; j < size; ++j)
    {
        for (Offset k = starts[to_size(j)]; k < starts[to_size(j) + 1]; ++k)
        {
            const int exponent = exponents[to_size(j)] + exponents[to_size(rows[to_size(k)])];
            Real &value = hessian.values[to_size(k)];
            value = std::ldexp(sign * value, -exponent);
        }
    }
    return all_finite(hessian.values);
}

std::optional<Real> shift_of(Index size, Offset stored)
{
    const Real rounding = Tolerances::compounded(stored + size);
    if (!std::isfinite(rounding))
    {
        return std::nullopt;
    }
    const Real n = static_cast<Real>(size);
    const Real underflow = round_up(round_up(kUnderflow * round_up(n * n)) * kTiniest);
    return round_up(rounding + underflow);
}

void shift(Hessian &hessian, Real amount)
{
    for (Index j = 0; j < hessian.pattern.size(); ++j)
    {
        Real &value = hessian.values[square_of(hessian, j)];
        value = round_down(value - amount);
    }
}

bool certifies(const linalg::LinearSolver &solver) noexcept
{
    const linalg::LinearSolver::Capabilities offered = solver.capabilities();
    return offered.inertia && offered.certified && !offered.quasidefinite;
}

bool definite(const linalg::Report &report, Index size) noexcept
{
    const bool exact = report.claim == linalg::Report::Claim::Exact;
    return exact && report.inertia.positive == size;
}

bool proved(Hessian hessian,
            Offset stored,
            linalg::LinearSolver &solver,
            Timing timing,
            const Deadline *deadline)
{
    const Index size = hessian.pattern.size();
    for (int trial = 0; trial < kTrials; ++trial)
    {
        const std::optional<Real> amount = shift_of(size, stored);
        if (!amount)
        {
            return false;
        }
        shift(hessian, *amount);
        const linalg::Report &report = solver.factor(hessian.values, timing, deadline);
        if (!definite(report, size))
        {
            return false;
        }
        if (report.statistics.stored <= stored)
        {
            return true;
        }
        stored = report.statistics.stored;
    }
    return false;
}

bool positive(Hessian hessian,
              linalg::LinearSolver &solver,
              Timing timing,
              const Deadline *deadline)
{
    const Index size = hessian.pattern.size();
    const bool separable = hessian.values.size() == to_size(size);
    if (separable)
    {
        return true;
    }
    if (!certifies(solver))
    {
        return false;
    }
    const std::vector<Real> unit(to_size(size), 1.0);
    const linalg::Report &analysed = solver.analyse(hessian.pattern, {.scale = unit}, timing);
    const Offset stored = analysed.statistics.stored;
    return proved(std::move(hessian), stored, solver, timing, deadline);
}

}

Curvature quadratic_curvature(std::span<const QuadraticTerm> terms,
                              linalg::LinearSolver &solver,
                              Timing timing,
                              const Deadline *deadline)
{
    if (terms.empty())
    {
        return Curvature::Affine;
    }
    if (deadline != nullptr && deadline->reached())
    {
        return Curvature::Unknown;
    }
    const std::vector<Index> variables = variables_of(terms);
    const std::vector<Entry> entries = entries_of(terms, variables);
    const Index size = to_index(variables.size());
    if (!canonical(entries, size))
    {
        return Curvature::Unknown;
    }
    Hessian hessian = hessian_of(entries, size);
    const int sign = sign_of(hessian);
    if (sign == 0 || !scale(hessian, sign))
    {
        return Curvature::Unknown;
    }
    if (!positive(std::move(hessian), solver, timing, deadline))
    {
        return Curvature::Unknown;
    }
    return sign > 0 ? Curvature::Convex : Curvature::Concave;
}

}
