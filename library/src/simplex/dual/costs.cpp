#include "simplex/dual/costs.hpp"

#include "core/stopping/stopping.hpp"
#include "simplex/form/scale.hpp"

#include <cstddef>

namespace biyos::simplex::dual
{

Costs::Costs(const Form &form, const Tolerances &tolerances)
    : costs_(form.objective.costs),
      allowances_(form.bounds.lower.size(),
                  stopping::threshold_of(1.0, tolerances.complementarity()))
{
    scale_dual(form, allowances_);
}

Real Costs::cost(Index variable) const noexcept
{
    const std::size_t j = to_size(variable);
    return j < costs_.size() ? costs_[j] : 0.0;
}

Real Costs::allowance(Index variable) const noexcept
{
    return allowances_[to_size(variable)];
}

}
