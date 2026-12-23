#pragma once

#include "core/numbers.hpp"

#include <span>
#include <vector>

namespace biyos::test
{

struct Dense
{
    Index size = 0;
    std::vector<Real> entries;

    Real &at(Index i, Index j) { return entries[to_size(j) * to_size(size) + to_size(i)]; }
    Real at(Index i, Index j) const { return entries[to_size(j) * to_size(size) + to_size(i)]; }
};

struct Partial
{
    Dense lu;
    std::vector<Index> rows;
};

Dense zeros(Index size);
Partial partial_of(Dense matrix);
std::vector<Real> solve_dense(const Partial &partial, std::span<const Real> b);
std::vector<Real> solve_dense_transposed(const Partial &partial, std::span<const Real> c);
Dense inverse_of(const Partial &partial);
std::vector<Real> times(const Dense &matrix, std::span<const Real> x);
std::vector<Real> times_transposed(const Dense &matrix, std::span<const Real> x);
Dense absolute(const Dense &matrix);

}
