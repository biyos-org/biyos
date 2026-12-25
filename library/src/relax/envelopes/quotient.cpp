#include "relax/envelopes/quotient.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "relax/envelopes/product.hpp"
#include "relax/envelopes/row.hpp"

#include <cmath>

namespace biyos::relax
{

namespace
{

Row<1> row_between(Real gain, Real lower, Real upper) noexcept
{
    const bool reached = std::isfinite(lower) || std::isfinite(upper);
    return within_cap(gain) && reached
               ? Row<1>{.coefficients = {-gain}, .lower = lower, .upper = upper}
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
        return {.below = row_between(gain.lower(), level.lower(), kInfinity),
                .above = row_between(gain.upper(), -kInfinity, level.upper())};
    }
    if (reciprocal.lower() <= 0.0 && reciprocal.upper() <= 0.0)
    {
        return {.below = row_between(gain.upper(), level.lower(), kInfinity),
                .above = row_between(gain.lower(), -kInfinity, level.upper())};
    }
    return {};
}

}
