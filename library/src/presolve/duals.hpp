#pragma once

#include "core/numbers.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/matrix.hpp"

#include <optional>
#include <span>

namespace biyos::presolve
{

struct Box
{
    std::span<const Real> lower;
    std::span<const Real> upper;
};

struct Multipliers
{
    std::span<Real> rows;
    std::span<Real> bounds;
};

Real bound_at(const Box &box, Index column, Side side) noexcept;
bool kept(Real used, Real presolved) noexcept;
std::optional<Side> binding(Real multiplier) noexcept;
void transfer(const Matrix &matrix, Index row, Real change, Multipliers multipliers) noexcept;
void drop(const Matrix &matrix, Index row, Multipliers multipliers) noexcept;

}
