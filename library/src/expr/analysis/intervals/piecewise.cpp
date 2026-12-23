#include "expr/analysis/intervals/piecewise.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/zero.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/points.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos
{

namespace
{

struct Piece
{
    std::size_t anchor;
    std::size_t segment;
    Real from;
    Real to;
};

bool is_flat(const PiecewiseLinear &pwl, std::size_t segment) noexcept
{
    return is_zero(pwl.y[segment + 1] - pwl.y[segment]);
}

std::size_t piece_of(std::span<const Real> x, Real t) noexcept
{
    const std::span<const Real> starts = x.subspan(1);
    return static_cast<std::size_t>(std::ranges::upper_bound(starts, t) - starts.begin());
}

Real before(Real x) noexcept
{
    return std::nextafter(x, -kInfinity);
}

Piece piece_at(const PiecewiseLinear &pwl, std::size_t anchor, Interval child) noexcept
{
    const std::size_t last = pwl.x.size() - 1;
    return {
        .anchor = anchor,
        .segment = (std::min)(anchor, last - 1),
        .from = anchor == 0 ? child.lower() : (std::max)(child.lower(), pwl.x[anchor]),
        .to = anchor == last ? child.upper() : (std::min)(child.upper(), before(pwl.x[anchor + 1])),
    };
}

Interval rise_over(Interval slope, Real from, Real t) noexcept
{
    if (std::isinf(t - from))
    {
        return slope * Interval::point(t) + -(slope * Interval::point(from));
    }
    return slope * (Interval::point(t) + Interval::point(-from));
}

Interval value_at(const PiecewiseLinear &pwl, const Piece &piece, Real t) noexcept
{
    const Real x = pwl.x[piece.anchor];
    const Real y = pwl.y[piece.anchor];
    if (is_zero(t - x))
    {
        return Interval::point(y);
    }
    return Interval::point(y) + rise_over(slope(pwl, piece.segment), x, t);
}

Real lowest(const PiecewiseLinear &pwl, const Piece &piece, Real t) noexcept
{
    return std::isinf(t) ? -kInfinity : value_at(pwl, piece, t).lower();
}

Real highest(const PiecewiseLinear &pwl, const Piece &piece, Real t) noexcept
{
    return std::isinf(t) ? kInfinity : value_at(pwl, piece, t).upper();
}

Interval range_of(const PiecewiseLinear &pwl, const Piece &piece) noexcept
{
    if (is_flat(pwl, piece.segment))
    {
        return Interval::point(pwl.y[piece.anchor]);
    }
    const bool rising = pwl.y[piece.segment + 1] > pwl.y[piece.segment];
    const Real low = rising ? piece.from : piece.to;
    const Real high = rising ? piece.to : piece.from;
    return {lowest(pwl, piece, low), highest(pwl, piece, high)};
}

}

Interval slope(const PiecewiseLinear &pwl, std::size_t segment) noexcept
{
    if (is_flat(pwl, segment))
    {
        return {0.0, 0.0};
    }
    const Interval rise = Interval::point(pwl.y[segment + 1]) + Interval::point(-pwl.y[segment]);
    return rise / (Interval::point(pwl.x[segment + 1]) + Interval::point(-pwl.x[segment]));
}

Interval piecewise(const PiecewiseLinear &pwl, Interval child) noexcept
{
    if (child.is_empty())
    {
        return Interval::empty();
    }
    const std::size_t first = piece_of(pwl.x, child.lower());
    const std::size_t last = piece_of(pwl.x, child.upper());
    Interval total = Interval::empty();
    for (std::size_t anchor = first; anchor <= last; ++anchor)
    {
        total = hull(total, range_of(pwl, piece_at(pwl, anchor, child)));
    }
    return total;
}

}
