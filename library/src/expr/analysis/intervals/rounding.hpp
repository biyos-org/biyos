#pragma once

#include "core/numbers.hpp"

namespace biyos
{

constexpr int kRoundedSteps = 1;
constexpr int kLibmUlps = 14;
constexpr int kLibmSteps = 256;
constexpr Real kHalfPiDown = 0x1.921fb54442d18p+0;
constexpr Real kHalfPiUp = 0x1.921fb54442d19p+0;

Real shifted(Real value, int steps) noexcept;
Real round_down(Real value) noexcept;
Real round_up(Real value) noexcept;
Real widen_down(Real value) noexcept;
Real widen_up(Real value) noexcept;
Real halfway(Real lower, Real upper) noexcept;

}
