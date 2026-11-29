#pragma once

#include "core/numbers.hpp"

#include <limits>

namespace biyos::linalg::symbolic
{

constexpr Offset saturated_sum(Offset a, Offset b) noexcept
{
    constexpr Offset kMost = (std::numeric_limits<Offset>::max)();
    return b > kMost - a ? kMost : a + b;
}

}
