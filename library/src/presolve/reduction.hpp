#pragma once

#include "core/numbers.hpp"
#include "model/model.hpp"
#include "presolve/matrix.hpp"

#include <cstddef>
#include <optional>
#include <vector>

namespace biyos::presolve
{

struct Step
{
    std::size_t slot = 0;
    Index row = kNone;
    Index column = kNone;
    Index into = kNone;
    Real ratio = 0.0;
};

enum class Cause
{
    Doubt,
    Constant,
    Bound,
};

struct Conflict
{
    Family family;
    Index index;
    Index other = kNone;
    Cause cause = Cause::Doubt;
    Index column = kNone;
    Origins origins = kGiven;
};

struct Reduction
{
    Matrix matrix;
    std::vector<Step> steps;
    std::optional<Conflict> conflict;
};

}
