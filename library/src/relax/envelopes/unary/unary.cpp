#include "relax/envelopes/unary/unary.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/zero.hpp"
#include "expr/analysis/curvature/outline.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "expr/graph/node.hpp"
#include "relax/envelopes/row.hpp"
#include "relax/envelopes/unary/line.hpp"
#include "relax/envelopes/unary/view.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <optional>

namespace biyos::relax
{

namespace
{

using Rows = std::array<Row<1>, 2>;

enum class Cover : std::uint8_t
{
    None,
    Curve,
    Tangent,
    Secant,
    Supports,
};

Cover cover_under(const View &curve, Interval box) noexcept
{
    if (curve.arc(curve.arcs(box).front()).curvature == Curvature::Unknown)
    {
        return Cover::None;
    }
    const Curvature curvature = curve.curvature(box);
    if (is_concave(curvature))
    {
        return is_convex(curvature) ? Cover::Tangent : Cover::Secant;
    }
    return is_convex(curvature) && curve.is_curved(box) ? Cover::Curve : Cover::Supports;
}

int size_of(Cover cover) noexcept
{
    switch (cover)
    {
    case Cover::None:
    case Cover::Curve:
        return 0;
    case Cover::Tangent:
    case Cover::Secant:
        return 1;
    case Cover::Supports:
        return 2;
    }
    return 0;
}

Row<1> row_of(const View &curve, const std::optional<Line> &line) noexcept
{
    if (!line.has_value())
    {
        return {};
    }
    const bool turned = curve.is_mirrored() != curve.is_negated();
    const Real coefficient = turned ? line->slope : -line->slope;
    if (curve.is_negated())
    {
        return {.coefficients = {coefficient}, .upper = -line->height};
    }
    return {.coefficients = {coefficient}, .lower = line->height};
}

Rows supports_under(const View &curve, Interval box) noexcept
{
    const View mirror = curve.mirror();
    const std::optional<Line> left = support_under(curve, box);
    const std::optional<Line> right = support_under(mirror, -box);
    if (left.has_value() && right.has_value() && is_zero(left->slope + right->slope))
    {
        return {row_of(curve, left)};
    }
    return {row_of(curve, left), row_of(mirror, right)};
}

Rows rows_under(const View &curve, Interval box) noexcept
{
    switch (cover_under(curve, box))
    {
    case Cover::None:
    case Cover::Curve:
        return {};
    case Cover::Tangent:
        return {row_of(curve, tangent_under(curve, box, halfway(box.lower(), box.upper())))};
    case Cover::Secant:
        return {row_of(curve, secant_under(curve, box))};
    case Cover::Supports:
        return supports_under(curve, box);
    }
    return {};
}

Interval curve_sides(const View &curve, Interval box) noexcept
{
    if (cover_under(curve, box) == Cover::Curve)
    {
        return {0.0, kInfinity};
    }
    if (cover_under(curve.negation(), box) == Cover::Curve)
    {
        return {-kInfinity, 0.0};
    }
    return Interval::entire();
}

Interval first_period(Interval box, Interval period) noexcept
{
    const Interval turn(0.0, period.upper());
    const Interval start = Interval::point(box.lower()) + turn;
    return meet(box, start.is_empty() ? Interval::point(box.upper()) - turn : start);
}

std::optional<Interval> cut_of(const Outline &outline, Interval box) noexcept
{
    const Interval closure = outline.domain().closure;
    if (box.lower() < closure.lower())
    {
        return Interval::point(closure.lower());
    }
    if (box.upper() > closure.upper())
    {
        return Interval::point(closure.upper());
    }
    const std::optional<Interval> period = outline.period();
    const Arcs arcs = outline.arcs(period.has_value() ? first_period(box, *period) : box);
    for (const std::int64_t position : arcs)
    {
        const Arc arc = outline.arc(position);
        if (arc.open_upper && position != arcs.back())
        {
            return Interval(arc.inner.upper(), outline.arc(position + 1).inner.lower());
        }
    }
    return std::nullopt;
}

std::optional<Real> point_inside(Interval box, Interval cut) noexcept
{
    for (const Real at : {cut.lower(), cut.upper()})
    {
        if (box.lower() < at && at < box.upper())
        {
            return at;
        }
    }
    return std::nullopt;
}

bool fits(const Outline &outline, Interval box) noexcept
{
    if (outline.arcs(box).empty())
    {
        return false;
    }
    const std::optional<Interval> period = outline.period();
    const Interval width = Interval::point(box.upper()) - Interval::point(box.lower());
    return !period.has_value() || width.upper() < period->lower();
}

Places places_over(const View &curve, Interval box) noexcept
{
    const Cover below = cover_under(curve, box);
    const Cover above = cover_under(curve.negation(), box);
    return {
        .below = size_of(below),
        .above = size_of(above),
        .curve = below != Cover::None && curve.is_curved(box),
    };
}

}

UnaryEnvelope unary_envelope(Operator op, Real constant, Interval box) noexcept
{
    const Outline outline = outline_of(op, constant);
    const std::optional<Interval> cut = cut_of(outline, box);
    if (cut.has_value())
    {
        return {.branch = point_inside(box, *cut)};
    }
    if (!fits(outline, box))
    {
        return {};
    }
    const View curve(op, constant);
    return {
        .below = rows_under(curve, box),
        .above = rows_under(curve.negation(), box),
        .curve = curve_sides(curve, box),
    };
}

Row<1> unary_tangent(Operator op, Real constant, Interval box, Real at) noexcept
{
    const Outline outline = outline_of(op, constant);
    const bool inside = box.lower() <= at && at <= box.upper();
    if (!inside || cut_of(outline, box).has_value() || !fits(outline, box))
    {
        return {};
    }
    const View curve(op, constant);
    for (const View &side : {curve, curve.negation()})
    {
        if (cover_under(side, box) == Cover::Curve)
        {
            return row_of(side, tangent_under(side, box, at));
        }
    }
    return {};
}

Places places_of(Operator op, Real constant) noexcept
{
    const Outline outline = outline_of(op, constant);
    const View curve(op, constant);
    const std::optional<Interval> period = outline.period();
    if (period.has_value())
    {
        return places_over(curve, {0.0, period->upper()});
    }
    const Interval closure = outline.domain().closure;
    if (!cut_of(outline, closure).has_value())
    {
        return places_over(curve, closure);
    }
    Places places;
    for (const std::int64_t position : outline.arcs(closure))
    {
        const Places piece = places_over(curve, outline.arc(position).outer);
        places.below = (std::max)(places.below, piece.below);
        places.above = (std::max)(places.above, piece.above);
        places.curve = places.curve || piece.curve;
    }
    return places;
}

}
