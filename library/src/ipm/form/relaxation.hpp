#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"

namespace biyos::ipm
{

Real relaxed_lower(Real lower, Band own, const Tolerances &tolerances) noexcept;
Real relaxed_upper(Real upper, Band own, const Tolerances &tolerances) noexcept;

}
