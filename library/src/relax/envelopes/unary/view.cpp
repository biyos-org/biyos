#include "relax/envelopes/unary/view.hpp"

#include "core/numbers.hpp"
#include "expr/analysis/curvature/outline.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/unary.hpp"
#include "expr/evaluation/derivatives/slopes.hpp"
#include "expr/graph/node.hpp"

#include <algorithm>
#include <cstdint>

namespace biyos::relax
{

namespace
{

Interval reflected(Interval value, bool turned) noexcept
{
    return turned ? -value : value;
}

}

View::View(Operator op, Real constant) noexcept
    : op_(op), constant_(constant), outline_(outline_of(op, constant))
{
}

View View::mirror() const noexcept
{
    View view = *this;
    view.mirrored_ = !mirrored_;
    return view;
}

View View::negation() const noexcept
{
    View view = *this;
    view.negated_ = !negated_;
    return view;
}

bool View::is_mirrored() const noexcept
{
    return mirrored_;
}

bool View::is_negated() const noexcept
{
    return negated_;
}

Patch View::over(Interval box) const noexcept
{
    const Interval image = image_of(op_, Interval::point(constant_), reflected(box, mirrored_));
    return {.box = box, .image = reflected(image, negated_)};
}

Patch View::at(Real point) const noexcept
{
    return over(Interval::point(point));
}

Interval View::slope(const Patch &patch) const noexcept
{
    const Interval child = reflected(patch.box, mirrored_);
    const Interval slope = slope_over(op_, constant_, child, reflected(patch.image, negated_));
    return reflected(slope, mirrored_ != negated_);
}

Arcs View::arcs(Interval box) const noexcept
{
    return outline_.arcs(reflected(box, mirrored_));
}

Arc View::arc(std::int64_t position) const noexcept
{
    Arc arc = outline_.arc(position);
    arc.inner = reflected(arc.inner, mirrored_);
    arc.outer = reflected(arc.outer, mirrored_);
    arc.curvature = turned(arc.curvature);
    return arc;
}

Curvature View::curvature(Interval box) const noexcept
{
    const Interval child = reflected(box, mirrored_);
    if (is_point(child))
    {
        return arc(outline_.arcs(child).front()).curvature;
    }
    return turned(outline_.profile(child).curvature);
}

bool View::is_curved(Interval box) const noexcept
{
    const auto bends = [this](std::int64_t position)
    { return arc(position).curvature != Curvature::Affine; };
    return std::ranges::any_of(arcs(box), bends);
}

Curvature View::turned(Curvature curvature) const noexcept
{
    return negated_ ? curvature_of(is_concave(curvature), is_convex(curvature)) : curvature;
}

}
