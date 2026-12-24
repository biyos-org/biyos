#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/matrix.hpp"

#include <span>
#include <vector>

namespace biyos::presolve
{

struct Merge
{
    Index into;
    Index row;
    Real mismatch;
};

std::vector<Merge> merges_of(const Matrix &matrix,
                             std::span<const Index> rows,
                             const Tolerances &tolerances);
Real ratio_of(const Matrix &matrix, Index into, Index row) noexcept;

}
