#pragma once

#include "core/numbers.hpp"
#include "ipm/barrier/barrier.hpp"

namespace biyos::ipm
{

class Monotone final : public Barrier
{
  public:
    static constexpr Real kStart = 0.1;

    Real start() const noexcept override;

  private:
    Real do_update(Real mu, const Subproblem &subproblem, Probe &probe) noexcept override;
};

}
