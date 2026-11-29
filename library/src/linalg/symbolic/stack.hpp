#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/forest.hpp"

#include <span>

namespace biyos::linalg::symbolic
{

struct Sizes
{
    Index front;
    Index contribution;
};

Offset block_of(Index order) noexcept;
Offset arrange(Children &children, std::span<const Sizes> sizes);

}
