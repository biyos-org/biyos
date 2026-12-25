#include "relax/envelopes/product.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "relax/envelopes/row.hpp"

#include <cmath>

namespace biyos::relax
{

namespace
{

Row<2> tangent_at(Real x, Real y) noexcept
{
    if (!within_cap(x) || !within_cap(y))
    {
        return {};
    }
    const Interval side = -(Interval::point(x) * Interval::point(y));
    return {.coefficients = {-y, -x}, .lower = side.lower(), .upper = side.upper()};
}

Row<2> below(Real x, Real y) noexcept
{
    Row<2> row = tangent_at(x, y);
    row.upper = kInfinity;
    return row;
}

Row<2> above(Real x, Real y) noexcept
{
    Row<2> row = tangent_at(x, y);
    row.lower = -kInfinity;
    return row;
}

bool pins(Interval factor, Interval other) noexcept
{
    return is_point(factor) && within_cap(factor.lower()) && !other.is_empty();
}

Real far_end(Interval box) noexcept
{
    const Real lower = within_cap(box.lower()) ? box.lower() : 0.0;
    const Real upper = within_cap(box.upper()) ? box.upper() : 0.0;
    return std::fabs(lower) > std::fabs(upper) ? lower : upper;
}

ProductEnvelope pinned_at(Real x, Real y) noexcept
{
    return {.below = {below(x, y)}, .above = {above(x, y)}};
}

}

ProductEnvelope product_envelope(Interval x, Interval y) noexcept
{
    if (pins(x, y))
    {
        return pinned_at(x.lower(), far_end(y));
    }
    if (pins(y, x))
    {
        return pinned_at(far_end(x), y.lower());
    }
    return {
        .below = {below(x.lower(), y.lower()), below(x.upper(), y.upper())},
        .above = {above(x.upper(), y.lower()), above(x.lower(), y.upper())},
    };
}

}
