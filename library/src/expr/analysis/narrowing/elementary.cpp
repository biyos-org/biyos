#include "expr/analysis/narrowing/elementary.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/elementary.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/periodic.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "expr/analysis/narrowing/parts.hpp"
#include "expr/analysis/narrowing/shaving.hpp"

#include <array>
#include <span>

namespace biyos::narrowing
{

namespace
{

using Plane = std::array<Interval, 2>;

Plane upper_half(Interval node, Interval y, Interval x) noexcept
{
    const auto misses_y = [&](Interval part) { return apart(atan2(part, x), node); };
    const Interval height = shaved(y, misses_y);
    const auto misses_x = [&](Interval part) { return apart(atan2(height, part), node); };
    return {height, shaved(x, misses_x)};
}

}

Interval inverted(Interval node, Interval child, Function value, Function inverse) noexcept
{
    return meet(child, inverse(meet(node, value(child))));
}

Interval mirrored(Interval node, Interval child, Function value, Function inverse) noexcept
{
    const Interval half = inverse(meet(node, value(child)));
    return hull(meet(child, half), meet(child, -half));
}

Interval bisected(Interval node, Interval child, Function value) noexcept
{
    return shaved(child, [&](Interval part) { return apart(value(part), node); });
}

Interval square(Interval root) noexcept
{
    return root * root;
}

Interval principal_tangent(Interval angle) noexcept
{
    const Interval inside = meet(angle, {-kHalfPiDown, kHalfPiDown});
    if (inside.is_empty())
    {
        return inside;
    }
    const Interval first = tan(Interval::point(inside.lower()));
    const Interval last = tan(Interval::point(inside.upper()));
    return {angle.lower() < -kHalfPiDown ? -kInfinity : first.lower(),
            angle.upper() > kHalfPiDown ? kInfinity : last.upper()};
}

void angle(Interval node, std::span<Interval> operands) noexcept
{
    const Interval y = operands[0];
    const Interval x = operands[1];
    const Interval below = y.lower() < 0.0 ? meet(-y, kNonnegative) : Interval::empty();
    const Plane upper = upper_half(node, meet(y, kNonnegative), x);
    const Plane lower = upper_half(-node, below, x);
    operands[0] = hull(upper[0], -lower[0]);
    operands[1] = hull(upper[1], lower[1]);
}

}
