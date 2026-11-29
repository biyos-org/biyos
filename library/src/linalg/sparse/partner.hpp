#pragma once

#include "core/numbers.hpp"

#include <span>

namespace biyos::linalg
{

constexpr Index kAlone = -1;

void check_pairs(Index size, std::span<const Index> pairs);

}
