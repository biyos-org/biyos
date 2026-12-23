#include "relax/envelopes/product.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "relax/envelopes/row.hpp"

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

}

ProductEnvelope product_envelope(Interval x, Interval y) noexcept
{
    return {
        .below = {below(x.lower(), y.lower()), below(x.upper(), y.upper())},
        .above = {above(x.upper(), y.lower()), above(x.lower(), y.upper())},
    };
}

}
