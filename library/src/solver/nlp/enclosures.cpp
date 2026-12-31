#include "solver/nlp/enclosures.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/curvature/domain.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/evaluation/gradient/gradient.hpp"
#include "expr/forms/terms.hpp"
#include "expr/graph/graph.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "relax/expressions.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace biyos::solver::nlp
{

namespace
{

constexpr Interval kNone{0.0, 0.0};

bool within(Real value, Interval range) noexcept
{
    return value >= range.lower() && value <= range.upper();
}

}

Enclosures::Enclosures(const Model &model, const Tolerances &tolerances)
    : model_(model), tolerances_(tolerances), ranges_(model),
      proof_(relax::box_of(model, tolerances)), adjoints_(to_size(model.graph().size()), kNone),
      workspace_(gradient_space(model.graph()), kNone), slopes_(proof_.size(), kNone)
{
    defined_.reserve(adjoints_.size());
    seeds_.reserve(to_size(model.n_functions()));
    for (Index column = 0; column < model.n_variables(); ++column)
    {
        const Offset node = model.graph().node_of(column);
        if (node >= 0)
        {
            leaves_.push_back({.node = node, .column = column});
        }
    }
}

void Enclosures::place(const ipm::Bounds &box, std::span<const Real> x)
{
    ranges_.place({.lower = x, .upper = x, .own = {}}, tolerances_);
    defined_nodes(model_.graph(), ranges_.nodes(), defined_);
    inside_ = holds(box, x);
    const auto open = [&](const Leaf &leaf)
    {
        const auto j = to_size(leaf.column);
        return box.lower[j] < box.upper[j];
    };
    pinned_ = std::ranges::none_of(leaves_, open);
}

std::optional<Enclosed> Enclosures::of(std::span<const Part> parts)
{
    const Interval value = total(parts);
    if (!inside_ || !is_finite(value) || !sweep(parts))
    {
        return std::nullopt;
    }
    return Enclosed{.least = value.lower(), .slopes = slopes_};
}

bool Enclosures::holds(const ipm::Bounds &box, std::span<const Real> x) const noexcept
{
    const auto inside = [&](const Leaf &leaf)
    {
        const auto j = to_size(leaf.column);
        const Interval proof = proof_[j];
        return within(box.lower[j], proof) && within(box.upper[j], proof) && within(x[j], proof);
    };
    return std::ranges::all_of(leaves_, inside);
}

Interval Enclosures::total(std::span<const Part> parts) const
{
    Interval value = kNone;
    for (const Part &part : parts)
    {
        const Interval margin =
            defined(part.function) ? ranges_.margin(part.function, part.side) : Interval::entire();
        value = value + margin * part.weight;
    }
    return value;
}

bool Enclosures::defined(Index function) const noexcept
{
    const Offset root = model_.roots(function, function + 1).front();
    return root == kNoRoot || defined_[to_size(root)];
}

bool Enclosures::sweep(std::span<const Part> parts)
{
    std::ranges::fill(slopes_, kNone);
    seeds_.clear();
    for (const Part &part : parts)
    {
        differentiate(part);
    }
    return (pinned_ || descend()) && std::ranges::all_of(slopes_, is_finite);
}

void Enclosures::differentiate(const Part &part) noexcept
{
    const Index next = part.function + 1;
    for (const LinearTerm &term : model_.linear_terms(part.function, next))
    {
        add(term.variable, Interval::point(term.coefficient) * part.weight);
    }
    for (const QuadraticTerm &term : model_.quadratic_terms(part.function, next))
    {
        const Interval factor = Interval::point(term.coefficient) * part.weight;
        add(term.row, factor * ranges_.box()[to_size(term.column)]);
        add(term.column, factor * ranges_.box()[to_size(term.row)]);
    }
    const Offset root = model_.roots(part.function, next).front();
    if (root != kNoRoot)
    {
        seeds_.push_back({.root = root, .weight = Interval::point(part.weight)});
    }
}

bool Enclosures::descend()
{
    const Graph &graph = model_.graph();
    if (!enclose_gradient(graph, ranges_.nodes(), defined_, seeds_, adjoints_, workspace_))
    {
        return false;
    }
    for (const Leaf &leaf : leaves_)
    {
        add(leaf.column, adjoints_[to_size(leaf.node)]);
    }
    return true;
}

void Enclosures::add(Index column, Interval slope) noexcept
{
    Interval &total = slopes_[to_size(column)];
    total = total + slope;
}

}
