#pragma once

#include "builders.hpp"
#include "core/numbers.hpp"
#include "random.hpp"

#include <cstdint>
#include <vector>

namespace biyos::test
{

using Integers = std::vector<std::int64_t>;

Integers singular_gram(Engine &engine, int size);
Quadratic quadratic_of(const Integers &gram, int size, Real shift);
Quadratic near_singular(Index pairs);

}
