#include "solver/pinned.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/intervals/enclosure.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/forms/terms.hpp"
#include "expr/graph/graph.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "solver/nlp/problem.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <span>
#include <vector>

namespace biyos::solver
{

namespace
{

std::vector<Interval> point_of(const ipm::Bounds &box)
{
    std::vector<Interval> point;
    point.reserve(box.lower.size());
    std::ranges::transform(box.lower, std::back_inserter(point), Interval::point);
    return point;
}

std::vector<Interval> nodes_at(std::span<const Interval> point,
                               const Graph &graph,
                               const Tolerances &tolerances)
{
    std::vector<Interval> nodes(to_size(graph.size()), Interval::entire());
    enclose(graph, point, tolerances, nodes);
    return nodes;
}

Interval range_of(const Model &model,
                  Index function,
                  std::span<const Interval> point,
                  std::span<const Interval> nodes)
{
    const Index next = function + 1;
    Interval value = Interval::point(model.constants(function, next).front());
    for (const LinearTerm &term : model.linear_terms(function, next))
    {
        value = value + Interval::point(term.coefficient) * point[to_size(term.variable)];
    }
    for (const QuadraticTerm &term : model.quadratic_terms(function, next))
    {
        const Interval product = point[to_size(term.row)] * point[to_size(term.column)];
        value = value + Interval::point(term.coefficient) * product;
    }
    const Offset root = model.roots(function, next).front();
    const Interval whole = root == kNoRoot ? value : value + nodes[to_size(root)];
    return whole.is_empty() ? Interval::entire() : whole;
}

Miss missed(std::size_t row, Real side, Real nearest, Real sign) noexcept
{
    const Real weight = sign / Tolerances::scale_of(side);
    return {.row = row, .weight = weight, .support = weight * side - weight * nearest};
}

std::optional<Miss> miss_of(std::size_t row,
                            const Interval &value,
                            const ipm::Bounds &sides,
                            const Tolerances &tolerances) noexcept
{
    const auto [lower, upper] =
        tolerances.accepted(sides.lower[row], sides.upper[row], sides.own[row]);
    if (value.upper() < lower)
    {
        return missed(row, sides.lower[row], value.upper(), 1.0);
    }
    if (value.lower() > upper)
    {
        return missed(row, sides.upper[row], value.lower(), -1.0);
    }
    return std::nullopt;
}

bool met(std::size_t row,
         const Interval &value,
         const ipm::Bounds &sides,
         const Tolerances &tolerances) noexcept
{
    const auto [lower, upper] =
        tolerances.assured(sides.lower[row], sides.upper[row], sides.own[row]);
    return lower <= value.lower() && value.upper() <= upper;
}

}

bool single(const ipm::Bounds &box) noexcept
{
    return std::ranges::equal(box.lower, box.upper, pinned);
}

Standing standing_of(const nlp::Problem &problem,
                     const ipm::Bounds &box,
                     const Model &model,
                     const Tolerances &tolerances,
                     Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "standing");
    const std::vector<Interval> point = point_of(box);
    const std::vector<Interval> nodes = nodes_at(point, model.graph(), tolerances);
    const std::span<const Index> rows = problem.functions().rows;
    const ipm::Bounds sides = problem.row_bounds();
    Standing standing;
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const Interval value = range_of(model, rows[i], point, nodes);
        const std::optional<Miss> miss = miss_of(i, value, sides, tolerances);
        standing.met = standing.met && met(i, value, sides, tolerances);
        if (miss && (!standing.miss || miss->support > standing.miss->support))
        {
            standing.miss = miss;
        }
    }
    return standing;
}

}
