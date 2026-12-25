#include "relax/envelopes/unary/touch.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "relax/envelopes/unary/view.hpp"

#include <cmath>
#include <cstdint>
#include <optional>

namespace biyos::relax
{

namespace
{

struct Side
{
    Real at;
    Real excess;
};

Interval excess(const View &curve, const Patch &start, const Patch &end) noexcept
{
    const Interval rise = curve.slope(end) * (end.box - start.box);
    return rise - (end.image - start.image);
}

bool is_before(Interval excess) noexcept
{
    return !excess.is_empty() && excess.upper() < 0.0;
}

bool is_past(Interval excess) noexcept
{
    return !excess.is_empty() && excess.lower() > 0.0;
}

Real crossing(const Side &before, const Side &past) noexcept
{
    const Real weight = before.excess / (before.excess - past.excess);
    const Real at = before.at + weight * (past.at - before.at);
    const bool inside = before.at < at && at < past.at;
    return inside ? at : halfway(before.at, past.at);
}

Real root_between(const View &curve, const Patch &start, Side before, Side past) noexcept
{
    bool halved = false;
    Real at = crossing(before, past);
    while (at > before.at)
    {
        const Interval found = excess(curve, start, curve.at(at));
        if (is_before(found))
        {
            before = {.at = at, .excess = found.upper()};
        }
        else if (is_past(found))
        {
            past = {.at = at, .excess = found.lower()};
        }
        else
        {
            return at;
        }
        halved = !halved;
        at = halved ? halfway(before.at, past.at) : crossing(before, past);
    }
    return past.at;
}

std::optional<Real> tangent_point(const View &curve, Real start, Interval part) noexcept
{
    if (!bounded(start) || part.lower() <= start)
    {
        return start;
    }
    const Patch from = curve.at(start);
    const Interval first = excess(curve, from, curve.at(part.lower()));
    const Interval last = excess(curve, from, curve.at(part.upper()));
    if (!first.is_empty() && !is_before(first))
    {
        return part.lower();
    }
    if (is_before(last))
    {
        return std::nullopt;
    }
    const Side before{.at = part.lower(), .excess = first.upper()};
    const Side past{.at = part.upper(), .excess = last.lower()};
    return root_between(curve, from, before, past);
}

std::optional<Real> touch_point(const View &curve, Interval box, const Arc &arc) noexcept
{
    const Interval part = meet(box, arc.inner);
    if (part.is_empty() || !is_convex(arc.curvature))
    {
        return std::nullopt;
    }
    if (is_concave(arc.curvature))
    {
        return halfway(part.lower(), part.upper());
    }
    return tangent_point(curve, box.lower(), part);
}

}

Real chord(const View &curve, Interval box) noexcept
{
    const Real width = box.upper() - box.lower();
    const Real lower = curve.at(box.lower()).image.lower();
    const Real upper = curve.at(box.upper()).image.lower();
    return width > 0.0 ? (upper - lower) / width : 0.0;
}

Touch lowest_touch(const View &curve, Interval box) noexcept
{
    Touch best{.slope = std::fmin(chord(curve, box), kInfinity), .at = box.lower()};
    for (const std::int64_t position : curve.arcs(box))
    {
        const std::optional<Real> at = touch_point(curve, box, curve.arc(position));
        if (!at.has_value())
        {
            continue;
        }
        const Real slope = curve.slope(curve.at(*at)).lower();
        if (slope < best.slope)
        {
            best = {.slope = slope, .at = *at};
        }
    }
    return best;
}

}
