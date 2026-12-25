#pragma once

#include "core/basis/status.hpp"
#include "presolve/duals.hpp"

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

}
