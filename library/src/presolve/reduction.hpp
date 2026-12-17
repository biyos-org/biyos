#pragma once

#include "core/numbers.hpp"
#include "model/model.hpp"
#include "presolve/rows.hpp"

#include <cstddef>
#include <optional>
#include <vector>

namespace biyos::presolve
{

inline constexpr Index kNone = -1;

struct Step
{
    std::size_t slot = 0;
    Index row = kNone;
    Index column = kNone;
};

struct Conflict
{
    Family family;
    Index index;
};

struct Reduction
{
    Rows rows;
    std::vector<Step> steps;
    std::optional<Conflict> conflict;
};

}
