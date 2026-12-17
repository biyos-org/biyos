#pragma once

#include "core/numbers.hpp"

#include <cstddef>

namespace biyos
{

constexpr std::size_t kLanes = 16;

Offset sweeps_of(std::size_t directions) noexcept;

}
