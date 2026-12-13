#include "ipm/start/push.hpp"

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::ipm
{

namespace
{

Real margin(Real bound, Real width) noexcept
{
    return (std::min)(Push::kMagnitude * (std::max)(1.0, std::abs(bound)), Push::kWidth * width);
}

Real pushed(Real value, Real lower, Real upper) noexcept
{
    const Real width = upper - lower;
    const Real low = std::isfinite(lower) ? lower + margin(lower, width) : lower;
    const Real high = std::isfinite(upper) ? upper - margin(upper, width) : upper;
    return (std::max)(low, (std::min)(value, high));
}

void push(const Box &box, std::span<Real> values) noexcept
{
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        values[i] = pushed(values[i], box.lower[i], box.upper[i]);
    }
}

}

void Push::do_point(const Form &form, std::span<Real> x) const noexcept
{
    push(form.relaxed().x, x);
}

void Push::do_complete(const Form &form, const Values &, Iterate &iterate) const noexcept
{
    push(form.relaxed().s, iterate.s);
    std::ranges::copy(form.original().multipliers.rows, iterate.lambda.begin());
    std::ranges::fill(iterate.w, 1.0);
}

}
