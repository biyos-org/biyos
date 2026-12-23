#include "expr/analysis/narrowing/periodic.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "expr/analysis/intervals/elementary.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/periodic.hpp"
#include "expr/analysis/intervals/rounding.hpp"

#include <algorithm>
#include <cmath>

namespace biyos::narrowing
{

namespace
{

constexpr Interval kPi{2.0 * kHalfPiDown, 2.0 * kHalfPiUp};
constexpr Interval kTurn{4.0 * kHalfPiDown, 4.0 * kHalfPiUp};

Real first_copy(Interval arc, Interval period, Real from) noexcept
{
    const Real turns = ((Interval::point(from) + -arc) / period).lower();
    if (!bounded(turns))
    {
        return from;
    }
    const Interval copy = arc + Interval::point(std::ceil(turns)) * period;
    const Interval reached = copy.upper() < from ? copy + period : copy;
    return (std::max)(from, reached.lower());
}

Interval copies(Interval arc, Interval period, Interval child) noexcept
{
    if (arc.is_empty() || child.is_empty())
    {
        return Interval::empty();
    }
    return {first_copy(arc, period, child.lower()), -first_copy(-arc, period, -child.upper())};
}

}

Interval sine(Interval node, Interval child) noexcept
{
    const Interval rising = asin(meet(node, sin(child)));
    const Interval falling = kPi + -rising;
    return hull(copies(rising, kTurn, child), copies(falling, kTurn, child));
}

Interval cosine(Interval node, Interval child) noexcept
{
    const Interval falling = acos(meet(node, cos(child)));
    return hull(copies(falling, kTurn, child), copies(-falling, kTurn, child));
}

Interval tangent(Interval node, Interval child) noexcept
{
    return copies(atan(meet(node, tan(child))), kPi, child);
}

}
