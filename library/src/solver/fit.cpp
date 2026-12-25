#include "solver/fit.hpp"

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/exact.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/reading.hpp"
#include "expr/forms/terms.hpp"
#include "ipm/form/problem.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/ranges.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace biyos::solver
{

namespace
{

struct Answer
{
    const nlp::Problem &problem;
    const Model &model;
    std::span<const Real> x;
};

struct Pinned
{
    std::vector<Real> lower;
    std::vector<Real> upper;
};

VariableKind kind_of(const Answer &answer, std::size_t column)
{
    return answer.model.variable(to_index(column)).kind;
}

bool whole(VariableKind kind, Real value, const Tolerances &tolerances) noexcept
{
    const std::optional<Real> integer = integer_of(kind, value, tolerances);
    return integer && is_zero(*integer - value);
}

bool placed(const Answer &answer, const Tolerances &tolerances)
{
    const ipm::Bounds box = answer.problem.variable_bounds();
    for (std::size_t j = 0; j < answer.x.size(); ++j)
    {
        const Real value = answer.x[j];
        const VariableKind kind = kind_of(answer, j);
        const bool held = box.lower[j] <= value && value <= box.upper[j];
        if (!held || (discrete(kind) && !whole(kind, value, tolerances)))
        {
            return false;
        }
    }
    return true;
}

void charge(ExactSum &excess, Real weight, Real left, Real right)
{
    excess.add_product(weight, left, right);
    excess.add_product(-half_unit(weight), std::fabs(left), std::fabs(right));
}

bool respects(const Answer &answer, Index function, Real side, Real sign)
{
    if (std::isinf(side))
    {
        return true;
    }
    const Index next = function + 1;
    ExactSum excess;
    charge(excess, -sign * side, 1.0, 1.0);
    charge(excess, sign * answer.model.constants(function, next).front(), 1.0, 1.0);
    for (const LinearTerm &term : answer.model.linear_terms(function, next))
    {
        charge(excess, sign * term.coefficient, answer.x[to_size(term.variable)], 1.0);
    }
    for (const QuadraticTerm &term : answer.model.quadratic_terms(function, next))
    {
        const Real left = answer.x[to_size(term.row)];
        const Real right = answer.x[to_size(term.column)];
        charge(excess, sign * term.coefficient, left, right);
    }
    return excess.known() && excess.sign() <= 0;
}

bool ordered(Real lower, Real upper) noexcept
{
    return read_down(lower, Reading::Typed) <= read_up(upper, Reading::Typed);
}

bool balanced(const Answer &answer, Index function, Real lower, Real upper)
{
    return read_down(lower, Reading::Typed) <= upper && respects(answer, function, upper, 1.0) &&
           respects(answer, function, lower, -1.0);
}

bool inside(Interval value, Real lower, Real upper) noexcept
{
    return lower <= value.lower() && value.upper() <= upper;
}

bool unbounded(Real lower, Real upper) noexcept
{
    return std::isinf(lower) && std::isinf(upper);
}

bool met(const Answer &answer, const Tolerances &tolerances)
{
    if (!placed(answer, tolerances))
    {
        return false;
    }
    Ranges ranges(answer.model);
    ranges.place({.lower = answer.x, .upper = answer.x, .own = {}}, tolerances);
    const std::vector<bool> defined = ranges.defined();
    const std::span<const Index> rows = answer.problem.functions().rows;
    const ipm::Bounds sides = answer.problem.row_bounds();
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const Index row = rows[i];
        const Real lower = sides.lower[i];
        const Real upper = sides.upper[i];
        const bool enclosed = defined[to_size(row)] && inside(ranges.of(row), lower, upper);
        if (enclosed || unbounded(lower, upper))
        {
            continue;
        }
        if (!ranges.polynomial(row) || !balanced(answer, row, lower, upper))
        {
            return false;
        }
    }
    return true;
}

std::optional<Pinned> pinned(const Answer &answer, const Tolerances &tolerances)
{
    const ipm::Bounds box = answer.problem.variable_bounds();
    Pinned pins;
    for (std::size_t j = 0; j < answer.x.size(); ++j)
    {
        const VariableKind kind = kind_of(answer, j);
        if (!discrete(kind))
        {
            pins.lower.push_back(read_down(box.lower[j], Reading::Typed));
            pins.upper.push_back(read_up(box.upper[j], Reading::Typed));
            continue;
        }
        const std::optional<Real> integer = integer_of(kind, answer.x[j], tolerances);
        if (!integer)
        {
            return std::nullopt;
        }
        pins.lower.push_back((std::max)(box.lower[j], *integer));
        pins.upper.push_back((std::min)(box.upper[j], *integer));
    }
    return pins;
}

bool missed(const Answer &answer, const Tolerances &tolerances, Timing timing)
{
    const ipm::Bounds sides = answer.problem.row_bounds();
    if (!std::ranges::equal(sides.lower, sides.upper, ordered))
    {
        return true;
    }
    const std::optional<Pinned> pins = pinned(answer, tolerances);
    if (!pins)
    {
        return false;
    }
    Ranges ranges(answer.model, Reading::Typed);
    const ipm::Bounds box{.lower = pins->lower, .upper = pins->upper, .own = {}};
    return vacant(answer.problem, box, ranges, tolerances, timing);
}

}

Fit fit_of(const nlp::Problem &problem,
           const Model &model,
           std::span<const Real> x,
           const Tolerances &tolerances,
           Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "fit");
    const Answer answer{.problem = problem, .model = model, .x = x};
    if (met(answer, tolerances))
    {
        return Fit::Exact;
    }
    return missed(answer, tolerances, timing) ? Fit::Tolerance : Fit::None;
}

}
