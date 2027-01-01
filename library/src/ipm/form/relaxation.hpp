#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"

namespace biyos::ipm
{

inline constexpr Real kRelaxation = 1e-2;

Real relaxed_lower(Real lower,
                   Band own,
                   const Tolerances &tolerances,
                   Real share = kRelaxation) noexcept;
Real relaxed_upper(Real upper,
                   Band own,
                   const Tolerances &tolerances,
                   Real share = kRelaxation) noexcept;

struct Extent
{
    Real lower = -kInfinity;
    Real upper = kInfinity;
};

struct Miss
{
    Real value = 0.0;
    Real bound = 0.0;
    Band own;
    Extent extent = {};
};

bool loosen_lower(Real &held, const Miss &miss, const Tolerances &tolerances) noexcept;
bool loosen_upper(Real &held, const Miss &miss, const Tolerances &tolerances) noexcept;
Real tighten_lower(Real &held, Real bound, Real multiplier, Real absorbed) noexcept;
Real tighten_upper(Real &held, Real bound, Real multiplier, Real absorbed) noexcept;
bool tighten_target(Real &held, Real bound, Real multiplier, Real absorbed) noexcept;
bool loosen_target(Real &held, const Miss &miss, const Tolerances &tolerances) noexcept;

}
