#pragma once

#include "core/basis/status.hpp"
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
    Real room(Index variable, basis::Status side) const noexcept;
    Real shift(Index variable, Real change) noexcept;
    void restore() noexcept;
    std::span<const Real> shifts() const noexcept;

  private:
    std::span<const Real> costs_;
    std::vector<Real> allowances_;
    std::vector<Real> shifts_;
};

}
