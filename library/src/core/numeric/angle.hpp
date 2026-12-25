#pragma once

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"

#include <cmath>

namespace biyos
{

inline Real angle(Real y, Real x) noexcept
{
    return std::atan2(unsigned_zero(y), unsigned_zero(x));
}

}
