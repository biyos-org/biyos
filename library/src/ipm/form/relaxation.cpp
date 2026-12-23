#include "ipm/form/relaxation.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"

#include <algorithm>

namespace biyos::ipm
{

namespace
{

constexpr Real kRelaxation = 1e-2;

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

}
