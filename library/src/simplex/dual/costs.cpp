#include "simplex/dual/costs.hpp"

#include "core/stopping/stopping.hpp"
#include "simplex/form/scale.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace biyos::simplex::dual
{

using basis::Status;

Costs::Costs(const Form &form, const Tolerances &tolerances)
    : costs_(form.objective.costs),
      allowances_(form.bounds.lower.size(),
                  stopping::threshold_of(1.0, tolerances.complementarity())),
      shifts_(allowances_.size(), 0.0)
{
    scale_dual(form, allowances_);
}

Real Costs::cost(Index variable) const noexcept
{
    const std::size_t j = to_size(variable);
    return j < costs_.size() ? costs_[j] + shifts_[j] : shifts_[j];
}

Real Costs::allowance(Index variable) const noexcept
{
    return allowances_[to_size(variable)];
}

Real Costs::room(Index variable, Status side) const noexcept
{
    const Real allowance = allowances_[to_size(variable)];
    const Real shift = shifts_[to_size(variable)];
    switch (side)
    {
    case Status::Lower:
        return allowance - shift;
    case Status::Upper:
        return allowance + shift;
    case Status::Zero:
        return allowance - std::abs(shift);
    case Status::Basic:
        return 0.0;
    }
    return 0.0;
}

Real Costs::shift(Index variable, Real change) noexcept
{
    const Real allowance = allowances_[to_size(variable)];
    Real &shift = shifts_[to_size(variable)];
    const Real wanted = shift + change;
    shift = (std::clamp)(wanted, -allowance, allowance);
    return shift - wanted;
}

void Costs::restore() noexcept
{
    std::ranges::fill(shifts_, 0.0);
}

std::span<const Real> Costs::shifts() const noexcept
{
    return shifts_;
}

}
