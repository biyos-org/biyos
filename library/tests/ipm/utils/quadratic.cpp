#include "quadratic.hpp"

#include "core/numbers.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

Real entry(const Function &function, Index size, Index i, Index j)
{
    if (function.quadratic.empty())
    {
        return 0.0;
    }
    return function.quadratic[to_size(i) * to_size(size) + to_size(j)];
}

Real value_of(const Function &function, Index size, std::span<const Real> x)
{
    Real sum = 0.0;
    for (Index i = 0; i < size; ++i)
    {
        sum += function.linear[to_size(i)] * x[to_size(i)];
        for (Index j = 0; j < size; ++j)
        {
            sum += 0.5 * x[to_size(i)] * entry(function, size, i, j) * x[to_size(j)];
        }
    }
    return sum;
}

void gradient_of(const Function &function, Index size, std::span<const Real> x, std::span<Real> g)
{
    for (Index i = 0; i < size; ++i)
    {
        Real sum = function.linear[to_size(i)];
        for (Index j = 0; j < size; ++j)
        {
            sum += entry(function, size, i, j) * x[to_size(j)];
        }
        g[to_size(i)] = sum;
    }
}

linalg::Columns dense_columns(Index height, Index width)
{
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    for (Index j = 0; j < width; ++j)
    {
        for (Index i = 0; i < height; ++i)
        {
            rows.push_back(i);
        }
        starts.push_back(to_offset(rows.size()));
    }
    return {height, std::move(starts), std::move(rows)};
}

bool flat(const Function &function)
{
    return function.quadratic.empty();
}

linalg::Pattern lower_of(Index size, Structure structure)
{
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    for (Index j = 0; j < size; ++j)
    {
        const Index last = structure == Structure::Dense ? size : j + 1;
        for (Index i = j; i < last; ++i)
        {
            rows.push_back(i);
        }
        starts.push_back(to_offset(rows.size()));
    }
    return {size, std::move(starts), std::move(rows)};
}

}

void Side::add(const Bound &bound)
{
    lower.push_back(bound.lower);
    upper.push_back(bound.upper);
    own.push_back(bound.own);
}

ipm::Bounds Side::bounds() const
{
    return {.lower = lower, .upper = upper, .own = own};
}

Quadratic::Quadratic(Function objective,
                     std::span<const Bound> variables,
                     std::span<const Row> rows,
                     Structure structure)
    : size_(to_index(variables.size())), objective_(std::move(objective)),
      jacobian_(dense_columns(to_index(rows.size()), size_)), hessian_(lower_of(size_, structure)),
      work_(variables.size())
{
    for (const Bound &bound : variables)
    {
        variables_.add(bound);
    }
    for (const Row &row : rows)
    {
        functions_.push_back(row.function);
        rows_.add(row.bound);
    }
}

ipm::Shape Quadratic::shape() const
{
    return {.variables = size_, .rows = to_index(functions_.size())};
}

ipm::Bounds Quadratic::variable_bounds() const
{
    return variables_.bounds();
}

ipm::Bounds Quadratic::row_bounds() const
{
    return rows_.bounds();
}

ipm::MultiplierStarts Quadratic::multiplier_starts() const
{
    return {.rows = multipliers_, .variables = bound_multipliers_};
}

void Quadratic::set_multipliers(std::vector<Real> rows, std::vector<Real> variables)
{
    multipliers_ = std::move(rows);
    bound_multipliers_ = std::move(variables);
}

const linalg::Columns &Quadratic::jacobian_pattern() const
{
    return jacobian_;
}

const linalg::Pattern &Quadratic::hessian_pattern() const
{
    return hessian_;
}

Real Quadratic::objective(std::span<const Real> x)
{
    return value_of(objective_, size_, x);
}

void Quadratic::gradient(std::span<const Real> x, std::span<Real> g)
{
    gradient_of(objective_, size_, x, g);
}

void Quadratic::rows(std::span<const Real> x, std::span<Real> values)
{
    for (std::size_t i = 0; i < functions_.size(); ++i)
    {
        values[i] = value_of(functions_[i], size_, x);
    }
}

void Quadratic::jacobian(std::span<const Real> x, std::span<Real> values)
{
    const std::size_t height = functions_.size();
    for (std::size_t i = 0; i < height; ++i)
    {
        gradient_of(functions_[i], size_, x, work_);
        for (std::size_t j = 0; j < to_size(size_); ++j)
        {
            values[j * height + i] = work_[j];
        }
    }
}

void Quadratic::hessian(std::span<const Real>,
                        Real weight,
                        std::span<const Real> weights,
                        std::span<Real> values)
{
    for (Index j = 0; j < size_; ++j)
    {
        for (Offset p = hessian_.starts()[to_size(j)]; p < hessian_.starts()[to_size(j) + 1]; ++p)
        {
            const Index i = hessian_.rows()[to_size(p)];
            Real sum = weight * entry(objective_, size_, i, j);
            for (std::size_t r = 0; r < functions_.size(); ++r)
            {
                sum += weights[r] * entry(functions_[r], size_, i, j);
            }
            values[to_size(p)] = sum;
        }
    }
}

bool Quadratic::linear() const
{
    return flat(objective_) && affine();
}

bool Quadratic::affine() const
{
    return std::ranges::all_of(functions_, flat);
}

}
