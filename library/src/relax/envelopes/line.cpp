#include "relax/envelopes/line.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "relax/envelopes/row.hpp"
#include "relax/envelopes/touch.hpp"
#include "relax/envelopes/view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>

namespace biyos::relax
{

namespace
{

Real least(Interval value) noexcept
{
    return value.is_empty() ? -kInfinity : value.lower();
}

std::optional<Line> line_of(Real slope, Real height) noexcept
{
    if (!within_cap(slope) || !std::isfinite(height))
    {
        return std::nullopt;
    }
    return Line{.slope = slope, .height = height};
}

Interval residual(const Patch &patch, Real slope) noexcept
{
    return patch.image - Interval::point(slope) * patch.box;
}

Interval tilt(Interval slope, Real line) noexcept
{
    const Interval rise = slope - Interval::point(line);
    const Real lower = identical(slope.lower(), line) ? 0.0 : rise.lower();
    const Real upper = identical(slope.upper(), line) ? 0.0 : rise.upper();
    return {lower, upper};
}

Real convex_height(const View &curve, Interval part, const Touch &touch) noexcept
{
    const Patch at = curve.at(touch.at);
    const Interval rise = tilt(curve.slope(at), touch.slope) * (part - at.box);
    return least(residual(at, touch.slope) + rise);
}

Real concave_height(const View &curve, Interval part, Real slope) noexcept
{
    const Real lower = least(residual(curve.at(part.lower()), slope));
    const Real upper = least(residual(curve.at(part.upper()), slope));
    return (std::min)(lower, upper);
}

Real gap_height(const View &curve, Interval box, Interval gap, Real slope) noexcept
{
    const Interval part = meet(box, gap);
    if (is_point(gap) || part.is_empty())
    {
        return kInfinity;
    }
    return least(residual(curve.over(part), slope));
}

Real inner_height(const View &curve, Interval box, const Arc &arc, const Touch &touch) noexcept
{
    const Interval part = meet(box, arc.inner);
    if (part.is_empty())
    {
        return kInfinity;
    }
    if (!is_convex(arc.curvature))
    {
        return is_concave(arc.curvature) ? concave_height(curve, part, touch.slope) : -kInfinity;
    }
    Real height = -kInfinity;
    for (const Real at : {part.lower(), part.upper(), touch.at})
    {
        const Real inside = std::clamp(at, part.lower(), part.upper());
        height = (std::max)(height, convex_height(curve, part, {touch.slope, inside}));
    }
    return height;
}

Real arc_height(const View &curve, Interval box, const Arc &arc, const Touch &touch) noexcept
{
    const Interval first(arc.outer.lower(), arc.inner.lower());
    const Interval last(arc.inner.upper(), arc.outer.upper());
    const Real before = gap_height(curve, box, first, touch.slope);
    const Real after = gap_height(curve, box, last, touch.slope);
    return (std::min)({before, inner_height(curve, box, arc, touch), after});
}

}

std::optional<Line> tangent_under(const View &curve, Interval box, Real at) noexcept
{
    const Interval slope = curve.slope(curve.at(at));
    const Real chosen = bounded(box.lower()) ? slope.lower() : slope.upper();
    return line_of(chosen, convex_height(curve, box, {.slope = chosen, .at = at}));
}

std::optional<Line> secant_under(const View &curve, Interval box) noexcept
{
    const Real slope = chord(curve, box);
    return line_of(slope, concave_height(curve, box, slope));
}

std::optional<Line> support_under(const View &curve, Interval box) noexcept
{
    const Touch touch = lowest_touch(curve, box);
    Real height = kInfinity;
    for (const std::int64_t position : curve.arcs(box))
    {
        height = (std::min)(height, arc_height(curve, box, curve.arc(position), touch));
    }
    return line_of(touch.slope, height);
}

}
