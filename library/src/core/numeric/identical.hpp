#pragma once

#include "core/numbers.hpp"

#include <bit>

namespace biyos
{

inline bool identical(Real a, Real b) noexcept
{
    return std::bit_cast<Bits>(a) == std::bit_cast<Bits>(b);
}

inline Bits ordinal(Real value) noexcept
{
    constexpr Bits kSign = Bits{1} << 63;
    const Bits bits = std::bit_cast<Bits>(value);
    return (bits & kSign) != 0 ? ~bits : bits | kSign;
}

inline bool precedes(Real a, Real b) noexcept
{
    return ordinal(a) < ordinal(b);
}

inline bool pinned(Real lower, Real upper) noexcept
{
    return identical(lower, upper);
}

}
