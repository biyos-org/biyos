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

constexpr Real kRelaxation = 1e-2;
constexpr Real kRoom = 0.5;

Real shifted(Real bound, Real shift) noexcept
{
    return bounded(bound) ? std::clamp(bound + shift, -kLargest, kLargest) : bound;
}

}

Real relaxed_lower(Real lower, Band own, const Tolerances &tolerances) noexcept
{
    return shifted(lower, -kRelaxation * tolerances.allowance(lower, own));
}

Real relaxed_upper(Real upper, Band own, const Tolerances &tolerances) noexcept
{
    return shifted(upper, kRelaxation * tolerances.allowance(upper, own));
}

bool loosen_lower(Real &held, const Miss &miss, const Tolerances &tolerances) noexcept
{
    Real mirrored = -held;
    const Miss opposite{.value = -miss.value, .bound = -miss.bound, .own = miss.own};
    const bool moved = loosen_upper(mirrored, opposite, tolerances);
    held = -mirrored;
    return moved;
}

bool loosen_upper(Real &held, const Miss &miss, const Tolerances &tolerances) noexcept
{
    const Real allowance = tolerances.allowance(miss.bound, miss.own);
    const Real share = kRelaxation * allowance;
    const Real wanted = (std::min)(miss.value + share, shifted(miss.bound, allowance));
    const bool near = held - miss.value < kRoom * share;
    if (!near || !(wanted > miss.value && wanted > held))
    {
        return false;
    }
    held = wanted;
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
