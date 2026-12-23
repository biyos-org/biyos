#include "relax/envelopes/square.hpp"

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "relax/envelopes/row.hpp"

namespace biyos::relax
{

namespace
{

Interval side_at(Real end, Real coefficient) noexcept
{
    const Interval point = Interval::point(end);
    return point * (point + Interval::point(coefficient));
}

}

Row<1> square_secant(Interval x) noexcept
{
    const Real coefficient = -(x.lower() + x.upper());
    if (!within_cap(coefficient))
    {
        return {};
    }
    const Interval side = hull(side_at(x.lower(), coefficient), side_at(x.upper(), coefficient));
    return {.coefficients = {coefficient}, .upper = side.upper()};
}

}
