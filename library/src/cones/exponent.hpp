#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"

#include <cmath>

namespace biyos::cones
{

inline int exponent_of(Real size) noexcept
{
    return size > 0.0 && size < kInfinity ? std::ilogb(size) : 0;
}

}
