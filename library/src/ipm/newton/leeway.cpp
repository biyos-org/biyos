#include "ipm/newton/leeway.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace biyos::ipm
{

namespace
{

void raise(std::span<const Real> noise, Real share, std::span<Real> out) noexcept
{
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        out[i] = (std::max)(noise[i], share);
    }
}

}

Leeway::Leeway(const Form &form, const Blocks &blocks, const Tolerances &tolerances)
    : form_(form), blocks_(blocks), tolerances_(tolerances), violation_(form, tolerances),
      noise_(form.counts(), blocks.size()), granted_{.floor = noise_, .share = noise_}
{
}

Real Leeway::shift(Real violation, Real multiplier) noexcept
{
    return kShare * violation / Tolerances::scale_of(multiplier);
}

void Leeway::measure(const Values &values, const Iterate &iterate) noexcept
{
    measure_noise(form_, blocks_, values, iterate, tolerances_, noise_);
}

const Leeway::Grant &Leeway::grant(const Residuals &residuals) noexcept
{
    const std::span<const Real> weights = violation_.weights();
    const Real total = kShare * violation_.norm(residuals.primal);
    for (std::size_t i = 0; i < weights.size(); ++i)
    {
        granted_.share.primal[i] = total * weights[i];
    }
    std::ranges::copy(noise_.primal, granted_.floor.primal.begin());
    const Real dual = kShare * stationarity_of(residuals.dual);
    raise(noise_.dual.x, dual, granted_.floor.dual.x);
    raise(noise_.dual.s, dual, granted_.floor.dual.s);
    return granted_;
}

}
