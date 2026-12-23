#pragma once

#include "core/numbers.hpp"

#include <cmath>

namespace biyos
{

inline Real larger(Real a, Real b) noexcept
{
    return std::isnan(b) || b > a ? b : a;
}

}
