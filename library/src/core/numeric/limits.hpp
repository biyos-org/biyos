#pragma once

#include "core/numbers.hpp"

#include <limits>

namespace biyos
{

inline constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
inline constexpr Real kTiniest = std::numeric_limits<Real>::denorm_min();
inline constexpr Real kLargest = (std::numeric_limits<Real>::max)();
inline constexpr Real kEpsilon = std::numeric_limits<Real>::epsilon();
inline constexpr Real kRoundoff = kEpsilon / 2.0;
inline constexpr Offset kLargestIndex = (std::numeric_limits<Index>::max)();
inline constexpr Offset kLargestOffset = (std::numeric_limits<Offset>::max)();

}
