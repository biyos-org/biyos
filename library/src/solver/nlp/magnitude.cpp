#include "solver/nlp/magnitude.hpp"

#include "core/numbers.hpp"
#include "core/numeric/exact.hpp"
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
#include <optional>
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

Products Magnitude::of(std::size_t row, std::span<const Real> x) const noexcept
{
    Products value;
    add_value(value, rows_[row], 1.0, x);
    return value;
}

std::optional<Real> Magnitude::exact(std::size_t row, std::span<const Real> x, ExactSum &sum) const
{
    const Index function = rows_[row];
    sum.clear();
    sum.add(model_.constants(function, function + 1).front());
    for (const LinearTerm &term : model_.linear_terms(function, function + 1))
    {
        sum.add_product(term.coefficient, x[to_size(term.variable)]);
    }
    for (const QuadraticTerm &term : model_.quadratic_terms(function, function + 1))
    {
        sum.add_product(x[to_size(term.column)], term.coefficient, x[to_size(term.row)]);
    }
    const Real value = sum.value();
    return std::isfinite(value) ? std::optional(value) : std::nullopt;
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
    if (!is_zero(weight))
    {
        add_value(sums.value, function, weight, x);
        add_slopes(sums.slopes, function, weight, x);
    }
}

void Magnitude::add_value(Products &value,
                          Index function,
                          Real weight,
                          std::span<const Real> x) const noexcept
{
    const Real factor = std::abs(weight);
    value.add(model_.constants(function, function + 1).front() * weight);
    for (const LinearTerm &term : model_.linear_terms(function, function + 1))
    {
        if (!is_zero(term.coefficient))
        {
            value.add(term.coefficient * x[to_size(term.variable)] * weight, factor);
        }
    }
    for (const QuadraticTerm &term : model_.quadratic_terms(function, function + 1))
    {
        if (!is_zero(term.coefficient))
        {
            const Real column = x[to_size(term.column)];
            value.add(term.coefficient * x[to_size(term.row)] * column * weight,
                      factor * (1.0 + std::abs(column)));
        }
    }
}

void Magnitude::add_slopes(std::span<Products> slopes,
                           Index function,
                           Real weight,
                           std::span<const Real> x) const noexcept
{
    const Real factor = std::abs(weight);
    for (const LinearTerm &term : model_.linear_terms(function, function + 1))
    {
        if (!is_zero(term.coefficient))
        {
            slopes[to_size(term.variable)].add(term.coefficient * weight);
        }
    }
    for (const QuadraticTerm &term : model_.quadratic_terms(function, function + 1))
    {
        if (is_zero(term.coefficient))
        {
            continue;
        }
        const auto row = to_size(term.row);
        const auto column = to_size(term.column);
        if (!is_zero(x[column]))
        {
            slopes[row].add(term.coefficient * x[column] * weight, factor);
        }
        if (!is_zero(x[row]))
        {
            slopes[column].add(term.coefficient * x[row] * weight, factor);
        }
    }
}

}
