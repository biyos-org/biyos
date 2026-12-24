#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"

namespace biyos::ipm
{

Real relaxed_lower(Real lower, Band own, const Tolerances &tolerances) noexcept;
Real relaxed_upper(Real upper, Band own, const Tolerances &tolerances) noexcept;

struct Miss
{
    Real value = 0.0;
    Real bound = 0.0;
    Band own;
};

bool loosen_lower(Real &held, const Miss &miss, const Tolerances &tolerances) noexcept;
bool loosen_upper(Real &held, const Miss &miss, const Tolerances &tolerances) noexcept;
bool loosen_target(Real &held, const Miss &miss, const Tolerances &tolerances) noexcept;

}
