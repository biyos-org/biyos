#pragma once

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/zero.hpp"

#include <cmath>

namespace biyos
{

inline bool halvable(Real value) noexcept
{
    return identical(2.0 * (value / 2.0), value);
}

inline bool exact_sum(Real a, Real b) noexcept
{
    const Real sum = a + b;
    const Real part = sum - a;
    return is_zero((a - (sum - part)) + (b - part));
}

inline bool exact_product(Real a, Real b) noexcept
{
    constexpr Real kLeast = 0x1p105 * kTiniest;
    const Real product = a * b;
    if (is_zero(product))
    {
        return is_zero(a) || is_zero(b);
    }
    return std::fabs(product) >= kLeast && is_zero(std::fma(a, b, -product));
}

}
