#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "simplex/form/form.hpp"

#include <span>
#include <vector>

namespace biyos::simplex::dual
{

class Costs
{
  public:
    Costs(const Form &form, const Tolerances &tolerances);

    Real cost(Index variable) const noexcept;
    Real allowance(Index variable) const noexcept;

  private:
    std::span<const Real> costs_;
    std::vector<Real> allowances_;
};

}
