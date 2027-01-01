#include "ipm/form/relaxation.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"

#include <algorithm>
#include <cmath>

namespace biyos::ipm
{

namespace
{

constexpr Real kRoom = 0.5;

Real shifted(Real bound, Real shift) noexcept
{
    return bounded(bound) ? std::clamp(bound + shift, -kLargest, kLargest) : bound;
}

}

Real relaxed_lower(Real lower, Band own, const Tolerances &tolerances, Real share) noexcept
{
    return shifted(lower, -share * tolerances.allowance(lower, own));
}

Real relaxed_upper(Real upper, Band own, const Tolerances &tolerances, Real share) noexcept
{
    return shifted(upper, share * tolerances.allowance(upper, own));
}

bool loosen_lower(Real &held, const Miss &miss, const Tolerances &tolerances) noexcept
{
    Real mirrored = -held;
    const Miss opposite{.value = -miss.value,
                        .bound = -miss.bound,
                        .own = miss.own,
                        .extent = {.lower = -miss.extent.upper, .upper = -miss.extent.lower}};
    const bool moved = loosen_upper(mirrored, opposite, tolerances);
    held = -mirrored;
    return moved;
}

bool loosen_upper(Real &held, const Miss &miss, const Tolerances &tolerances) noexcept
{
    const Real allowance = tolerances.allowance(miss.bound, miss.own);
    const Real share = kRelaxation * allowance;
    const Real most = (std::min)(shifted(miss.bound, allowance), miss.extent.upper);
    const Real wanted = (std::min)(miss.value + share, most);
    const bool near = held - miss.value < kRoom * share;
    if (!near || !(wanted > miss.value && wanted > held))
    {
        return false;
    }
    held = wanted;
    return true;
}

Real tighten_lower(Real &held, Real bound, Real multiplier, Real absorbed) noexcept
{
    Real mirrored = -held;
    const Real moved = tighten_upper(mirrored, -bound, -multiplier, absorbed);
    held = -mirrored;
    return moved;
}

Real tighten_upper(Real &held, Real bound, Real multiplier, Real absorbed) noexcept
{
    const Real move = held - bound;
    if (!bounded(bound) || !(-multiplier * move > absorbed))
    {
        return 0.0;
    }
    const Real former = held;
    held = bound + absorbed / -multiplier;
    return former - held;
}

bool tighten_target(Real &held, Real bound, Real multiplier, Real absorbed) noexcept
{
    const Real move = held - bound;
    if (!(std::abs(multiplier * move) > absorbed))
    {
        return false;
    }
    held = bound + std::copysign(absorbed / std::abs(multiplier), move);
    return true;
}

bool loosen_target(Real &held, const Miss &miss, const Tolerances &tolerances) noexcept
{
    const Real allowance = tolerances.allowance(miss.bound, miss.own);
    const Real distance = std::abs(miss.value - miss.bound);
    const Real gain =
        identical(held, miss.bound) ? Tolerances::bound_move(miss.bound) : kRelaxation * allowance;
    const Real least = std::abs(held - miss.bound) + gain;
    if (!(distance > least && distance <= allowance))
    {
        return false;
    }
    held = miss.value;
    return true;
}

}
