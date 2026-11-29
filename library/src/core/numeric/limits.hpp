#pragma once

#include "core/numbers.hpp"

#include <limits>

namespace biyos
{

inline constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
inline constexpr Real kTiniest = std::numeric_limits<Real>::denorm_min();

}
