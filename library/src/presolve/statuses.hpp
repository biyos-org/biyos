#pragma once

#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"

#include <optional>
#include <span>

namespace biyos::presolve
{

struct Statuses
{
    std::span<basis::Status> rows;
    std::span<basis::Status> columns;
};

struct Vertex
{
    Multipliers multipliers;
    Statuses statuses;
};

struct Tie
{
    Index row;
    Range box;
    Origins origins;
    Real factor;
};

std::optional<Side> active_side(basis::Status status, Range sides, Real multiplier) noexcept;
basis::Status resting(Side side, Range box) noexcept;
void absorb(basis::Status &row, basis::Status &record, const Tie &tie) noexcept;

}
