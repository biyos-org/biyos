#pragma once

#include "core/numbers.hpp"
#include "presolve/rows.hpp"

#include <span>

namespace biyos::presolve
{

struct Multipliers
{
    std::span<Real> rows;
    std::span<Real> bounds;
};

void transfer(const Rows &rows, Index row, Real change, Multipliers multipliers) noexcept;

}
