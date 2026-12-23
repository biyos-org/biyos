#include "dense.hpp"

#include <cmath>
#include <utility>

namespace biyos::test
{

namespace
{

Index largest_below(const Dense &matrix, Index k)
{
    Index best = k;
    for (Index i = k + 1; i < matrix.size; ++i)
    {
        if (std::abs(matrix.at(i, k)) > std::abs(matrix.at(best, k)))
        {
            best = i;
        }
    }
    return best;
}

void swap_rows(Dense &matrix, Index a, Index b)
{
    for (Index j = 0; j < matrix.size; ++j)
    {
        std::swap(matrix.at(a, j), matrix.at(b, j));
    }
}

void eliminate(Dense &matrix, Index k)
{
    for (Index i = k + 1; i < matrix.size; ++i)
    {
        matrix.at(i, k) /= matrix.at(k, k);
        for (Index j = k + 1; j < matrix.size; ++j)
        {
            matrix.at(i, j) -= matrix.at(i, k) * matrix.at(k, j);
        }
    }
}

}

Dense zeros(Index size)
{
    return Dense{.size = size, .entries = std::vector<Real>(to_size(size) * to_size(size), 0.0)};
}

Partial partial_of(Dense matrix)
{
    Partial partial{.lu = std::move(matrix), .rows = {}};
    const Index size = partial.lu.size;
    for (Index i = 0; i < size; ++i)
    {
        partial.rows.push_back(i);
    }
    for (Index k = 0; k < size; ++k)
    {
        const Index best = largest_below(partial.lu, k);
        swap_rows(partial.lu, k, best);
        std::swap(partial.rows[to_size(k)], partial.rows[to_size(best)]);
        eliminate(partial.lu, k);
    }
    return partial;
}

std::vector<Real> solve_dense(const Partial &partial, std::span<const Real> b)
{
    const Dense &lu = partial.lu;
    std::vector<Real> x(b.size());
    for (Index k = 0; k < lu.size; ++k)
    {
        x[to_size(k)] = b[to_size(partial.rows[to_size(k)])];
        for (Index j = 0; j < k; ++j)
        {
            x[to_size(k)] -= lu.at(k, j) * x[to_size(j)];
        }
    }
    for (Index k = lu.size - 1; k >= 0; --k)
    {
        for (Index j = k + 1; j < lu.size; ++j)
        {
            x[to_size(k)] -= lu.at(k, j) * x[to_size(j)];
        }
        x[to_size(k)] /= lu.at(k, k);
    }
    return x;
}

std::vector<Real> solve_dense_transposed(const Partial &partial, std::span<const Real> c)
{
    const Dense &lu = partial.lu;
    std::vector<Real> w(c.begin(), c.end());
    for (Index k = 0; k < lu.size; ++k)
    {
        for (Index j = 0; j < k; ++j)
        {
            w[to_size(k)] -= lu.at(j, k) * w[to_size(j)];
        }
        w[to_size(k)] /= lu.at(k, k);
    }
    for (Index k = lu.size - 1; k >= 0; --k)
    {
        for (Index j = k + 1; j < lu.size; ++j)
        {
            w[to_size(k)] -= lu.at(j, k) * w[to_size(j)];
        }
    }
    std::vector<Real> y(c.size());
    for (Index k = 0; k < lu.size; ++k)
    {
        y[to_size(partial.rows[to_size(k)])] = w[to_size(k)];
    }
    return y;
}

Dense inverse_of(const Partial &partial)
{
    const Index size = partial.lu.size;
    Dense inverse = zeros(size);
    std::vector<Real> unit(to_size(size), 0.0);
    for (Index j = 0; j < size; ++j)
    {
        unit[to_size(j)] = 1.0;
        const std::vector<Real> column = solve_dense(partial, unit);
        unit[to_size(j)] = 0.0;
        for (Index i = 0; i < size; ++i)
        {
            inverse.at(i, j) = column[to_size(i)];
        }
    }
    return inverse;
}

std::vector<Real> times(const Dense &matrix, std::span<const Real> x)
{
    std::vector<Real> y(to_size(matrix.size), 0.0);
    for (Index j = 0; j < matrix.size; ++j)
    {
        for (Index i = 0; i < matrix.size; ++i)
        {
            y[to_size(i)] += matrix.at(i, j) * x[to_size(j)];
        }
    }
    return y;
}

std::vector<Real> times_transposed(const Dense &matrix, std::span<const Real> x)
{
    std::vector<Real> y(to_size(matrix.size), 0.0);
    for (Index j = 0; j < matrix.size; ++j)
    {
        for (Index i = 0; i < matrix.size; ++i)
        {
            y[to_size(j)] += matrix.at(i, j) * x[to_size(i)];
        }
    }
    return y;
}

Dense absolute(const Dense &matrix)
{
    Dense result = matrix;
    for (Real &entry : result.entries)
    {
        entry = std::abs(entry);
    }
    return result;
}

}
