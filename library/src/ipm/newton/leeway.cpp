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
      noise_(form.counts(), blocks.size()), granted_(form.counts(), blocks.size())
{
}

void Leeway::measure(const Values &values, const Iterate &iterate) noexcept
{
    measure_noise(form_, blocks_, values, iterate, tolerances_, noise_);
}

const Residuals &Leeway::grant(const Residuals &residuals) noexcept
{
    const std::span<const Real> weights = violation_.weights();
    const Real total = kShare * violation_.norm(residuals.primal);
    const Real each = total / static_cast<Real>(weights.size());
    for (std::size_t i = 0; i < weights.size(); ++i)
    {
        granted_.primal[i] = (std::max)(noise_.primal[i], each * weights[i]);
    }
    const Real dual = kShare * stationarity_of(residuals.dual);
    raise(noise_.dual.x, dual, granted_.dual.x);
    raise(noise_.dual.s, dual, granted_.dual.s);
    return granted_;
}

}
