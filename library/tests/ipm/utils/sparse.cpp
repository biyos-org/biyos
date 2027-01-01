#include "sparse.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "graphs.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "quadratic.hpp"

#include <algorithm>
#include <memory>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

linalg::Columns pattern_of(std::span<const Column> columns, Index height)
{
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    for (const Column &column : columns)
    {
        rows.insert(rows.end(), column.rows.begin(), column.rows.end());
        starts.push_back(to_offset(rows.size()));
    }
    return {height, std::move(starts), std::move(rows)};
}

std::vector<Column> unit_columns(Index count)
{
    std::vector<Column> columns;
    for (Index i = 0; i < count; ++i)
    {
        columns.push_back({.cost = 1.0,
                           .bound = {.lower = 0.0, .upper = kInfinity},
                           .rows = {i},
                           .values = {1.0}});
    }
    return columns;
}

Column dense_column(Index height)
{
    std::vector<Index> rows(to_size(height));
    std::iota(rows.begin(), rows.end(), 0);
    std::vector<Real> values(rows.size(), 0.5);
    values.back() = 1.0;
    return {.cost = 0.0,
            .bound = {.lower = 0.0, .upper = 4.0},
            .rows = std::move(rows),
            .values = std::move(values)};
}

std::unique_ptr<Sparse> program_of(std::span<const Column> columns, Index height)
{
    const std::vector<Bound> rows(to_size(height), Bound{.lower = 1.0, .upper = 1.0});
    return std::make_unique<Sparse>(columns, rows);
}

}

Sparse::Sparse(std::span<const Column> columns, std::span<const Bound> rows)
    : jacobian_(pattern_of(columns, to_index(rows.size()))),
      hessian_(diagonal(to_index(columns.size())))
{
    for (const Column &column : columns)
    {
        costs_.push_back(column.cost);
        values_.insert(values_.end(), column.values.begin(), column.values.end());
        variables_.add(column.bound);
    }
    for (const Bound &bound : rows)
    {
        rows_.add(bound);
    }
}

ipm::Shape Sparse::shape() const
{
    return {.variables = jacobian_.width(), .rows = jacobian_.height()};
}

ipm::Bounds Sparse::variable_bounds() const
{
    return variables_.bounds();
}

ipm::Bounds Sparse::row_bounds() const
{
    return rows_.bounds();
}

ipm::MultiplierStarts Sparse::multiplier_starts() const
{
    return {};
}

const linalg::Columns &Sparse::jacobian_pattern() const
{
    return jacobian_;
}

const linalg::Pattern &Sparse::hessian_pattern() const
{
    return hessian_;
}

Real Sparse::objective(std::span<const Real> x)
{
    return std::inner_product(costs_.begin(), costs_.end(), x.begin(), 0.0);
}

void Sparse::gradient(std::span<const Real>, std::span<Real> g)
{
    std::ranges::copy(costs_, g.begin());
}

void Sparse::rows(std::span<const Real> x, std::span<Real> values)
{
    linalg::multiply(jacobian_, values_, x, values);
}

void Sparse::jacobian(std::span<const Real>, std::span<Real> values)
{
    std::ranges::copy(values_, values.begin());
}

void Sparse::hessian(std::span<const Real>, Real, std::span<const Real>, std::span<Real> values)
{
    std::ranges::fill(values, 0.0);
}

bool Sparse::linear() const
{
    return true;
}

std::unique_ptr<Sparse> identity(Index height)
{
    return program_of(unit_columns(height), height);
}

std::unique_ptr<Sparse> covered(Index height, Index diagonal)
{
    std::vector<Column> columns = unit_columns(diagonal);
    columns.push_back(dense_column(height));
    return program_of(columns, height);
}

}
