#include "cones/wide.hpp"

#include "core/numbers.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace biyos::cones
{

namespace
{

using std::numbers::ln2;

constexpr Real kTail = 2.3190468138462996e-17;
constexpr Real kFarthest = 0x1p23;

}

Wide norm_of(const Wide &a, const Wide &b) noexcept
{
    const int exponent = shared(a, b);
    return {std::hypot(a.at(exponent), b.at(exponent)), exponent};
}

Real log_of(const Wide &value) noexcept
{
    const Real plain = value.value();
    if (std::isnormal(plain))
    {
        return std::log(plain);
    }
    return std::log(value.part()) + value.exponent() * ln2;
}

Wide exp_of(Real power) noexcept
{
    const Real plain = std::exp(power);
    if (std::isnormal(plain))
    {
        return plain;
    }
    const Real turns = std::nearbyint(power / ln2);
    const Real whole = (std::min)(kFarthest, (std::max)(-kFarthest, turns));
    const Real rest = std::fma(-whole, ln2, power) - whole * kTail;
    return {std::exp(rest), static_cast<int>(whole)};
}

}
