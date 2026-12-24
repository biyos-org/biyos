#pragma once

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/zero.hpp"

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

}
