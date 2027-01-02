#pragma once

#include "core/numbers.hpp"

#include <cstddef>
#include <span>

namespace biyos::linalg
{

struct Range
{
    Index first;
    Index last;
};

Range range_of(std::span<const Offset> starts, std::size_t part, std::size_t parts) noexcept;
std::size_t most_lanes(Index size, Offset entries) noexcept;

}
