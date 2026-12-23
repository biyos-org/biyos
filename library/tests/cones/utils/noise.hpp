#pragma once

#include "core/numbers.hpp"

#include <cstddef>

namespace biyos::test
{

Real rounding(std::size_t entries, Real magnitude);
bool agrees(Real value, Real expected, Real noise);

}
