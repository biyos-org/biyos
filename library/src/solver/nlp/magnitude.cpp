#include "solver/nlp/magnitude.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"
#include "model/utils/linear.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/lagrangian.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::solver::nlp
{

void Products::add(Real product, Real factor) noexcept
{
    magnitude += std::abs(product);
    factors += factor;
    ++terms;
}

Real Products::error() const noexcept
{
    return terms == 0 ? 0.0 : Tolerances::rounding(magnitude, factors, terms);
}

Magnitude::Magnitude(const Model &model, const Functions &functions)
    : model_(model), objective_(functions.objective), rows_(functions.rows),
      quadratic_(quadratic_functions(model))
{
}

bool Magnitude::covers(std::size_t row) const noexcept
{
    return covers(rows_[row], 1.0);
}

bool Magnitude::covers(const Weights &weights) const noexcept
{
    if (objective_ && !covers(*objective_, weights.objective))
    {
        return false;
    }
    for (std::size_t i = 0; i < rows_.size(); ++i)
    {
        if (!covers(rows_[i], weights.rows[i]))
        {
            return false;
        }
    }
    return true;
}

bool Magnitude::covers(Index function, Real weight) const noexcept
{
    return is_zero(weight) || quadratic_[to_size(function)];
}

Products Magnitude::of(const Weights &weights,
                       std::span<const Real> x,
                       std::span<Products> slopes) const noexcept
{
    std::ranges::fill(slopes, Products{});
    Sums sums{.value = {}, .slopes = slopes};
    if (objective_)
    {
        add(sums, *objective_, weights.objective, x);
    }
    for (std::size_t i = 0; i < rows_.size(); ++i)
    {
        add(sums, rows_[i], weights.rows[i], x);
    }
    return sums.value;
}

void Magnitude::add(Sums &sums, Index function, Real weight, std::span<const Real> x) const noexcept
{
    if (is_zero(weight))
    {
        return;
    }
    const Real factor = std::abs(weight);
    sums.value.add(model_.constants(function, function + 1).front() * weight);
    for (const LinearTerm &term : model_.linear_terms(function, function + 1))
    {
        if (is_zero(term.coefficient))
        {
            continue;
        }
        const auto j = to_size(term.variable);
        sums.value.add(term.coefficient * x[j] * weight, factor);
        sums.slopes[j].add(term.coefficient * weight);
    }
    for (const QuadraticTerm &term : model_.quadratic_terms(function, function + 1))
    {
        if (is_zero(term.coefficient))
        {
            continue;
        }
        const auto row = to_size(term.row);
        const auto column = to_size(term.column);
        const Real column_slope = term.coefficient * x[row];
        const Real row_slope = term.coefficient * x[column];
        sums.value.add(column_slope * x[column] * weight, factor * (1.0 + std::abs(x[column])));
        if (!is_zero(x[column]))
        {
            sums.slopes[row].add(row_slope * weight, factor);
        }
        if (!is_zero(x[row]))
        {
            sums.slopes[column].add(column_slope * weight, factor);
        }
    }
}

}
