#include "relax/envelopes/piecewise.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/piecewise.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "expr/graph/points.hpp"
#include "relax/envelopes/row.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::relax
{

namespace
{

class Polyline
{
  public:
    Polyline(const PiecewiseLinear &pwl, Interval box) noexcept;

    Polyline negation() const noexcept;

    std::size_t last() const noexcept { return end_ - begin_ + 1; }

    bool is_negated() const noexcept { return negated_; }

    Real place(std::size_t vertex) const noexcept;
    Interval image(std::size_t vertex) const noexcept;
    Real slope_after(std::size_t vertex) const noexcept;
    Interval rise_after(std::size_t vertex) const noexcept;
    Interval slope_range() const noexcept;
    bool is_corner(std::size_t vertex) const noexcept;

  private:
    std::size_t segment_after(std::size_t vertex) const noexcept;

    Interval signed_of(Interval value) const noexcept { return negated_ ? -value : value; }

    PiecewiseLinear pwl_;
    Interval box_;
    std::size_t begin_;
    std::size_t end_;
    bool negated_ = false;
};

struct Edge
{
    Real slope;
    std::size_t end;
};

std::size_t first_after(std::span<const Real> x, Real at) noexcept
{
    return static_cast<std::size_t>(std::ranges::upper_bound(x, at) - x.begin());
}

std::size_t first_from(std::span<const Real> x, Real at) noexcept
{
    return static_cast<std::size_t>(std::ranges::lower_bound(x, at) - x.begin());
}

Interval width_of(Real from, Real to) noexcept
{
    return Interval::point(to) - Interval::point(from);
}

Polyline::Polyline(const PiecewiseLinear &pwl, Interval box) noexcept
    : pwl_(pwl), box_(box), begin_(first_after(pwl.x, box.lower())),
      end_((std::max)(begin_, first_from(pwl.x, box.upper())))
{
}

Polyline Polyline::negation() const noexcept
{
    Polyline other = *this;
    other.negated_ = !negated_;
    return other;
}

Real Polyline::place(std::size_t vertex) const noexcept
{
    if (vertex == 0)
    {
        return box_.lower();
    }
    return vertex == last() ? box_.upper() : pwl_.x[begin_ + vertex - 1];
}

Interval Polyline::image(std::size_t vertex) const noexcept
{
    return signed_of(piecewise(pwl_, Interval::point(place(vertex))));
}

std::size_t Polyline::segment_after(std::size_t vertex) const noexcept
{
    return std::clamp(begin_ + vertex, std::size_t{1}, pwl_.x.size() - 1) - 1;
}

Real Polyline::slope_after(std::size_t vertex) const noexcept
{
    const Real steepness = slope_of(pwl_, segment_after(vertex));
    return negated_ ? -steepness : steepness;
}

Interval Polyline::rise_after(std::size_t vertex) const noexcept
{
    const Interval steepness = signed_of(biyos::slope(pwl_, segment_after(vertex)));
    return steepness * width_of(place(vertex), place(vertex + 1));
}

Interval Polyline::slope_range() const noexcept
{
    const Interval left = signed_of(biyos::slope(pwl_, 0));
    const Interval right = signed_of(biyos::slope(pwl_, pwl_.x.size() - 2));
    return box_.is_empty() ? Interval::empty()
                           : Interval(bounded(box_.lower()) ? -kInfinity : left.upper(),
                                      bounded(box_.upper()) ? kInfinity : right.lower());
}

bool Polyline::is_corner(std::size_t vertex) const noexcept
{
    return vertex == last() || slope_after(vertex - 1) < slope_after(vertex);
}

std::size_t lowest_corner(const Polyline &line, Real slope) noexcept
{
    std::size_t lowest = line.last();
    Real least = kInfinity;
    Real height = 0.0;
    for (std::size_t k = 1; k <= line.last(); ++k)
    {
        if (line.is_corner(k) && height <= least)
        {
            least = height;
            lowest = k;
        }
        if (k < line.last())
        {
            height += (line.slope_after(k) - slope) * (line.place(k + 1) - line.place(k));
        }
    }
    return lowest;
}

Edge first_edge(const Polyline &line) noexcept
{
    const Real slope = line.slope_range().lower();
    return {
        .slope = slope,
        .end = bounded(line.place(0)) ? 0 : lowest_corner(line, slope),
    };
}

Real edge_slope(const Polyline &line, std::size_t start, std::size_t end, Interval rise) noexcept
{
    const Real from = line.place(start);
    const Real to = line.place(end);
    if (from >= to)
    {
        return 0.0;
    }
    const Interval climb = line.image(end) - line.image(start);
    const Interval slope = meet(climb, rise) / width_of(from, to);
    return halfway(slope.lower(), slope.upper());
}

Edge next_edge(const Polyline &line, std::size_t start) noexcept
{
    Edge edge{.slope = line.slope_range().upper(), .end = line.last()};
    std::size_t kept = start;
    Interval rise = Interval::point(0.0);
    Interval tail = rise;
    for (std::size_t k = start + 1; k <= line.last() && bounded(line.place(k)); ++k)
    {
        const Interval step = line.rise_after(k - 1);
        rise = rise + step;
        tail = tail + step;
        if (line.is_corner(k) && edge_slope(line, kept, k, tail) <= edge.slope)
        {
            const Real slope = edge_slope(line, start, k, rise);
            edge = {.slope = (std::min)(slope, edge.slope), .end = k};
            kept = k;
            tail = Interval::point(0.0);
        }
    }
    return edge;
}

Real height_of(const Polyline &line, Real slope) noexcept
{
    Real height = kInfinity;
    for (std::size_t k = 0; k <= line.last(); ++k)
    {
        const Interval rise = Interval::point(slope) * Interval::point(line.place(k));
        height = (std::min)(height, (line.image(k) - rise).lower());
    }
    return height;
}

std::size_t add_row(const Polyline &line, Real slope, std::span<Row<1>> rows) noexcept
{
    const Real height = within_cap(slope) ? height_of(line, slope) : -kInfinity;
    if (!std::isfinite(height))
    {
        return 0;
    }
    rows.front() = line.is_negated() ? Row<1>{.coefficients = {slope}, .upper = -height}
                                     : Row<1>{.coefficients = {-slope}, .lower = height};
    return 1;
}

std::size_t write_hull(const Polyline &line, std::span<Row<1>> rows) noexcept
{
    std::ranges::fill(rows, Row<1>{});
    if (line.slope_range().is_empty())
    {
        return 0;
    }
    Edge edge = first_edge(line);
    std::size_t written = add_row(line, edge.slope, rows);
    while (edge.end < line.last())
    {
        const Edge next = next_edge(line, edge.end);
        if (next.slope > edge.slope)
        {
            written += add_row(line, next.slope, rows.subspan(written));
            edge.slope = next.slope;
        }
        edge.end = next.end;
    }
    return written;
}

}

std::size_t most_edges(const PiecewiseLinear &pwl, Interval box) noexcept
{
    return Polyline(pwl, box).last() + 1;
}

std::size_t piecewise_below(const PiecewiseLinear &pwl,
                            Interval box,
                            std::span<Row<1>> rows) noexcept
{
    return write_hull(Polyline(pwl, box), rows);
}

std::size_t piecewise_above(const PiecewiseLinear &pwl,
                            Interval box,
                            std::span<Row<1>> rows) noexcept
{
    return write_hull(Polyline(pwl, box).negation(), rows);
}

}
