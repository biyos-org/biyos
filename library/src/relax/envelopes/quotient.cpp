#include "relax/envelopes/quotient.hpp"

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "relax/envelopes/product.hpp"
#include "relax/envelopes/row.hpp"

#include <cmath>

namespace biyos::relax
{

namespace
{

Row<1> floor_row(Real gain, Real level) noexcept
{
    return within_cap(gain) && std::isfinite(level)
               ? Row<1>{.coefficients = {-gain}, .lower = level}
               : Row<1>{};
}

Row<1> ceiling_row(Real gain, Real level) noexcept
{
    return within_cap(gain) && std::isfinite(level)
               ? Row<1>{.coefficients = {-gain}, .upper = level}
               : Row<1>{};
}

}

QuotientEnvelope quotient_envelope(Interval w, Interval y) noexcept
{
    if (y.lower() < 0.0 && y.upper() > 0.0)
    {
        return {.branch = 0.0};
    }
    const auto [below, above] = product_envelope(w, y);
    return y.lower() < 0.0 ? QuotientEnvelope{.below = below, .above = above}
                           : QuotientEnvelope{.below = above, .above = below};
}

RatioEnvelope ratio_envelope(Affine top, Affine bottom, Interval reciprocal) noexcept
{
    const Interval level = Interval::point(top.slope) / Interval::point(bottom.slope);
    const Interval gain = Interval::point(top.constant) - level * Interval::point(bottom.constant);
    if (reciprocal.lower() >= 0.0 && reciprocal.upper() >= 0.0)
    {
        return {.below = floor_row(gain.lower(), level.lower()),
                .above = ceiling_row(gain.upper(), level.upper())};
    }
    if (reciprocal.lower() <= 0.0 && reciprocal.upper() <= 0.0)
    {
        return {.below = floor_row(gain.upper(), level.lower()),
                .above = ceiling_row(gain.lower(), level.upper())};
    }
    return {};
}

}
