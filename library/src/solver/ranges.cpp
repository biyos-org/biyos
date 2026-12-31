#include "solver/ranges.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/curvature/domain.hpp"
#include "expr/analysis/intervals/enclosure.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/reading.hpp"
#include "expr/forms/terms.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "model/utils/linear.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <span>
#include <vector>

namespace biyos::solver
{

Ranges::Ranges(const Model &model, Reading reading)
    : model_(model), reading_(reading), covered_(covered_functions(model)),
      nodes_(to_size(model.graph().size()), Interval::entire())
{
    box_.reserve(to_size(model.n_variables()));
}

void Ranges::place(const ipm::Bounds &box, const Tolerances &tolerances)
{
    const auto between = [](Real lower, Real upper) { return Interval(lower, upper); };
    box_.clear();
    std::ranges::transform(box.lower, box.upper, std::back_inserter(box_), between);
    enclose(model_.graph(), box_, tolerances, nodes_, reading_);
}

Interval Ranges::of(Index function) const
{
    return margin(function, 0.0);
}

Interval Ranges::margin(Index function, Real side) const
{
    if (covered_[to_size(function)])
    {
        return Interval::entire();
    }
    const Index next = function + 1;
    const Real constant = model_.constants(function, next).front();
    Interval value = read(constant, reading_) - Interval::point(side);
    for (const LinearTerm &term : model_.linear_terms(function, next))
    {
        value = value + read(term.coefficient, reading_) * box_[to_size(term.variable)];
    }
    for (const QuadraticTerm &term : model_.quadratic_terms(function, next))
    {
        const Interval product = box_[to_size(term.row)] * box_[to_size(term.column)];
        value = value + read(term.coefficient, reading_) * product;
    }
    const Offset root = model_.roots(function, next).front();
    const Interval whole = root == kNoRoot ? value : value + nodes_[to_size(root)];
    return whole.is_empty() ? Interval::entire() : whole;
}

bool Ranges::polynomial(Index function) const
{
    return !covered_[to_size(function)] && model_.roots(function, function + 1).front() == kNoRoot;
}

std::vector<Existence> Ranges::existence() const
{
    std::vector<bool> defined;
    defined_nodes(model_.graph(), nodes_, defined);
    const std::span<const Offset> roots = model_.roots(0, model_.n_functions());
    std::vector<Existence> functions(roots.size(), Existence::Proved);
    for (std::size_t function = 0; function < roots.size(); ++function)
    {
        const Offset root = roots[function];
        if (root != kNoRoot && !defined[to_size(root)])
        {
            const bool empty = nodes_[to_size(root)].is_empty();
            functions[function] = empty ? Existence::Refuted : Existence::Unknown;
        }
    }
    return functions;
}

std::vector<Interval> Ranges::proved() const
{
    const std::vector<Existence> known = existence();
    std::vector<Interval> functions(known.size(), Interval::entire());
    for (std::size_t function = 0; function < known.size(); ++function)
    {
        if (known[function] == Existence::Proved)
        {
            functions[function] = of(to_index(function));
        }
    }
    return functions;
}

bool Ranges::reaches(Index function, Real lower, Real upper) const
{
    const Interval value = of(function);
    return !(value.upper() < read_down(lower, reading_)) &&
           !(value.lower() > read_up(upper, reading_));
}

std::span<const Interval> Ranges::box() const noexcept
{
    return box_;
}

std::span<const Interval> Ranges::nodes() const noexcept
{
    return nodes_;
}

bool crossed(const ipm::Bounds &box) noexcept
{
    for (std::size_t j = 0; j < box.lower.size(); ++j)
    {
        if (box.upper[j] < box.lower[j])
        {
            return true;
        }
    }
    return false;
}

bool vacant(const nlp::Problem &problem,
            const ipm::Bounds &box,
            Ranges &ranges,
            const Tolerances &tolerances,
            Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "vacant");
    if (crossed(box))
    {
        return true;
    }
    ranges.place(box, tolerances);
    const std::span<const Index> rows = problem.functions().rows;
    const ipm::Bounds sides = problem.row_bounds();
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        if (!ranges.reaches(rows[i], sides.lower[i], sides.upper[i]))
        {
            return true;
        }
    }
    return false;
}

}
