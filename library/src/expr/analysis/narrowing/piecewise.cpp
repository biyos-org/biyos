#include "expr/analysis/narrowing/piecewise.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/piecewise.hpp"
#include "expr/analysis/narrowing/parts.hpp"
#include "expr/graph/points.hpp"

#include <cstddef>

namespace biyos::narrowing
{

namespace
{

Interval span_of(const PiecewiseLinear &pwl, std::size_t segment) noexcept
{
    const bool first = segment == 0;
    const bool last = segment + 2 == pwl.x.size();
    return {first ? -kInfinity : pwl.x[segment], last ? kInfinity : pwl.x[segment + 1]};
}

Interval segment_part(Interval node, const PiecewiseLinear &pwl, std::size_t segment) noexcept
{
    const Interval rise = node + Interval::point(-pwl.y[segment]);
    const Interval run = cofactor(rise, slope(pwl, segment), Interval::entire());
    return Interval::point(pwl.x[segment]) + run;
}

}

Interval piecewise(Interval node, const PiecewiseLinear &pwl, Interval child) noexcept
{
    if (child.is_empty())
    {
        return child;
    }
    const std::size_t last = segment_of(pwl.x, child.upper());
    Interval total = Interval::empty();
    for (std::size_t segment = segment_of(pwl.x, child.lower()); segment <= last; ++segment)
    {
        const Interval inside = meet(child, span_of(pwl, segment));
        total = hull(total, meet(inside, segment_part(node, pwl, segment)));
    }
    return total;
}

}
