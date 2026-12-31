#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"

#include <span>
#include <vector>

namespace biyos::test
{

struct Areas
{
    Offset front;
    Offset block;
};

std::vector<Areas> areas_of(std::span<const linalg::symbolic::Node> nodes);
Offset simulated(const linalg::symbolic::Children &children, std::span<const Areas> areas);

}
