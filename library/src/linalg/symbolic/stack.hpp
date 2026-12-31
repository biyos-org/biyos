#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"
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
void arrange(Children &children, std::span<const Sizes> sizes);
Offset stack_of(std::span<const Node> nodes);

}
