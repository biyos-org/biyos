#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <type_traits>

namespace biyos::relax
{

inline constexpr Real kCoefficientCap = 0x1p26;

static_assert(kCoefficientCap * kCoefficientCap * kEpsilon <= 1.0);

inline bool within_cap(Real coefficient) noexcept
{
    return std::fabs(coefficient) <= kCoefficientCap;
}

template <std::size_t Factors>
using Coefficients =
    std::conditional_t<Factors == std::dynamic_extent, std::span<Real>, std::array<Real, Factors>>;

template <std::size_t Factors = std::dynamic_extent> struct Row
{
    Coefficients<Factors> coefficients{};
    Real lower = -kInfinity;
    Real upper = kInfinity;
};

}
