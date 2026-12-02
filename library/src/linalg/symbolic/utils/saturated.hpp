#pragma once

#include "core/numbers.hpp"

#include <cmath>
#include <limits>

namespace biyos::linalg::symbolic
{

constexpr Offset saturated_sum(Offset a, Offset b) noexcept
{
    constexpr Offset kMost = (std::numeric_limits<Offset>::max)();
    return b > kMost - a ? kMost : a + b;
}

template <typename T> T share_of(T value, Real ratio) noexcept
{
    const Real room = std::ceil(ratio * static_cast<Real>(value));
    const Real limit = static_cast<Real>((std::numeric_limits<T>::max)());
    return room < limit ? static_cast<T>(room) : (std::numeric_limits<T>::max)();
}

}
