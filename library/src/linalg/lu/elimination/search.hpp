#pragma once

#include "core/numbers.hpp"
#include "linalg/lu/elimination/elimination.hpp"

#include <optional>

namespace biyos::linalg::lu
{

struct Pick
{
    Offset cost;
    Index row;
    Index position;
};

std::optional<Pick> search(Elimination &elimination, Real u) noexcept;

}
