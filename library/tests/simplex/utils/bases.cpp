#include "bases.hpp"

#include "bounds.hpp"
#include "growth.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <numeric>
#include <utility>

namespace biyos::test
{

using basis::Status;

simplex::Matrix matrix_of(Index height, const std::vector<Column> &columns)
{
    Basis all = basis_of(height, columns, {});
    return simplex::Matrix{.pattern = std::move(all.columns), .values = std::move(all.values)};
}

simplex::Matrix random_matrix(Engine &engine, Index size, Index extras)
{
    Basis drawn = random_basis(engine, {.size = size, .extras = extras, .spread = 0});
    return simplex::Matrix{.pattern = std::move(drawn.columns), .values = std::move(drawn.values)};
}

simplex::Basis basis_with(Index rows, Index variables, const std::vector<Index> &basics)
{
    std::vector<Status> statuses(to_size(variables), Status::Lower);
    for (const Index j : basics)
    {
        statuses[to_size(j)] = Status::Basic;
    }
    return simplex::Basis(rows, std::move(statuses));
}

simplex::Basis slack_basis(const simplex::Matrix &columns)
{
    const Index rows = columns.pattern.height();
    std::vector<Index> logicals(to_size(rows));
    std::iota(logicals.begin(), logicals.end(), columns.pattern.width());
    return basis_with(rows, columns.pattern.width() + rows, logicals);
}

std::vector<Index> held(const simplex::Basis &basis)
{
    return {basis.header().begin(), basis.header().end()};
}

std::vector<Status> statuses_of(const simplex::Basis &basis)
{
    return {basis.statuses().begin(), basis.statuses().end()};
}

Basis view_of(const simplex::Matrix &columns, const simplex::Basis &basis)
{
    return Basis{.columns = columns.pattern,
                 .values = columns.values,
                 .chosen = held(basis),
                 .logical = linalg::Logical::Negated};
}

std::vector<Real> dense_column(const simplex::Matrix &columns, Index variable)
{
    std::vector<Real> result(to_size(columns.pattern.height()), 0.0);
    const Index width = columns.pattern.width();
    if (variable >= width)
    {
        result[to_size(variable - width)] = -1.0;
        return result;
    }
    const std::size_t first = to_size(columns.pattern.starts()[to_size(variable)]);
    const std::span<const Index> rows = columns.pattern.column(variable);
    for (std::size_t k = 0; k < rows.size(); ++k)
    {
        result[to_size(rows[k])] = columns.values[first + k];
    }
    return result;
}

std::vector<Real> unit_vector(Index size, Index position)
{
    std::vector<Real> result(to_size(size), 0.0);
    result[to_size(position)] = 1.0;
    return result;
}

Index largest(std::span<const Real> x)
{
    std::size_t result = 0;
    for (std::size_t p = 0; p < x.size(); ++p)
    {
        result = std::abs(x[p]) > std::abs(x[result]) ? p : result;
    }
    return to_index(result);
}

void expect_solves(linalg::Lu lu, const Basis &basis)
{
    Engine engine(basis.chosen.size());
    const std::vector<Real> b = random_vector(engine, basis.columns.height());
    std::vector<Real> x = b;
    std::vector<Real> y = b;
    lu.solve(x);
    lu.solve_transposed(y);
    const Solved direct{.rhs = b, .solution = x};
    const Solved transposed{.rhs = b, .solution = y};
    EXPECT_EQ(residual_violations(basis, direct, growth_of(lu, x)), 0);
    EXPECT_EQ(transposed_violations(basis, transposed, transposed_growth_of(lu, y)), 0);
    EXPECT_EQ(agreement_of(basis, direct, growth_of(lu, x)).violations, 0);
    const Growth growth = transposed_growth_of(lu, y);
    EXPECT_EQ(transposed_agreement_of(basis, transposed, growth).violations, 0);
}

}
