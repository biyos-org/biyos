#pragma once

#include "core/numbers.hpp"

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

inline bool all_finite(std::span<const Real> values) noexcept
{
    return first_nonfinite(values) == values.size();
}

}
