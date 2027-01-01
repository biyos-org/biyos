#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace biyos::linalg::symbolic
{

constexpr Offset saturated_sum(Offset a, Offset b) noexcept
{
    return b > kLargestOffset - a ? kLargestOffset : a + b;
}

constexpr Offset saturated_product(Offset a, Offset b) noexcept
{
    return b != 0 && a > kLargestOffset / b ? kLargestOffset : a * b;
}

constexpr Offset saturated_difference(Offset a, Offset b) noexcept
{
    return a - (std::min)(a, b);
}

template <typename T> T share_of(T value, Real ratio) noexcept
{
    const Real room = std::ceil(ratio * static_cast<Real>(value));
    const Real limit = static_cast<Real>((std::numeric_limits<T>::max)());
    return room < limit ? static_cast<T>(room) : (std::numeric_limits<T>::max)();
}

}
