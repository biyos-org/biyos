#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"

#include <array>
#include <cmath>
#include <cstddef>

namespace biyos::relax
{

inline constexpr Real kCoefficientCap = 0x1p26;

static_assert(kCoefficientCap * kCoefficientCap * kEpsilon <= 1.0);

inline bool within_cap(Real coefficient) noexcept
{
    return std::fabs(coefficient) <= kCoefficientCap;
}

template <std::size_t Factors> struct Row
{
    std::array<Real, Factors> coefficients{};
    Real lower = -kInfinity;
    Real upper = kInfinity;
};

}
