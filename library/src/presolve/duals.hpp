#pragma once

#include "core/numbers.hpp"
#include "presolve/matrix.hpp"

#include <span>

namespace biyos::presolve
{

struct Multipliers
{
    std::span<Real> rows;
    std::span<Real> bounds;
};

void transfer(const Matrix &matrix, Index row, Real change, Multipliers multipliers) noexcept;
void drop(const Matrix &matrix, Index row, Multipliers multipliers) noexcept;

}
