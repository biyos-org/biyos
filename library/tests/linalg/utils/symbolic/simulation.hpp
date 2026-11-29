#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/stack.hpp"

#include <span>

namespace biyos::test
{

Offset simulated(const linalg::symbolic::Children &children,
                 std::span<const linalg::symbolic::Sizes> sizes);

}
