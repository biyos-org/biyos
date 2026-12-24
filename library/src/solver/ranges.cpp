#include "solver/ranges.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/enclosure.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/forms/terms.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"

#include <algorithm>
#include <iterator>
#include <vector>

namespace biyos::solver
{

Ranges::Ranges(const Model &model)
    : model_(model), nodes_(to_size(model.graph().size()), Interval::entire())
{
    box_.reserve(to_size(model.n_variables()));
}

void Ranges::place(const ipm::Bounds &box, const Tolerances &tolerances)
{
    const auto between = [](Real lower, Real upper) { return Interval(lower, upper); };
    box_.clear();
    std::ranges::transform(box.lower, box.upper, std::back_inserter(box_), between);
    enclose(model_.graph(), box_, tolerances, nodes_);
}

Interval Ranges::of(Index function) const
{
    const Index next = function + 1;
    Interval value = Interval::point(model_.constants(function, next).front());
    for (const LinearTerm &term : model_.linear_terms(function, next))
    {
        value = value + Interval::point(term.coefficient) * box_[to_size(term.variable)];
    }
    for (const QuadraticTerm &term : model_.quadratic_terms(function, next))
    {
        const Interval product = box_[to_size(term.row)] * box_[to_size(term.column)];
        value = value + Interval::point(term.coefficient) * product;
    }
    const Offset root = model_.roots(function, next).front();
    const Interval whole = root == kNoRoot ? value : value + nodes_[to_size(root)];
    return whole.is_empty() ? Interval::entire() : whole;
}

}
