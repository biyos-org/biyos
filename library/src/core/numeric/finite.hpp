#pragma once

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/zero.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos
{

inline std::size_t first_nonfinite(std::span<const Real> values) noexcept
{
    const auto bad = std::ranges::find_if(values, [](Real value) { return !std::isfinite(value); });
    return static_cast<std::size_t>(bad - values.begin());
}

inline bool bounded(Real bound) noexcept
{
    return !std::isinf(bound);
}

inline bool limited(Real lower, Real upper) noexcept
{
    const bool open = lower <= -kInfinity && upper >= kInfinity;
    return !open;
}

inline bool all_finite(std::span<const Real> values) noexcept
{
    return first_nonfinite(values) == values.size();
}

inline bool scales_exactly(Real factor) noexcept
{
    return is_zero(factor) || identical(std::abs(factor), 1.0);
}

inline bool product_fits(Real left, Real right) noexcept
{
    const Real product = left * right;
    const bool exact = scales_exactly(left) || scales_exactly(right);
    return exact ? std::isfinite(product) : std::isnormal(product);
}

}
