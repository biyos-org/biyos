#pragma once

#include "core/numbers.hpp"
#include "ipm/barrier/barrier.hpp"

namespace biyos::ipm
{

class Monotone final : public Barrier
{
  public:
    static constexpr Real kStart = 0.1;
    static constexpr Real kLinear = 0.2;
    static constexpr Real kPower = 1.5;
    static constexpr Real kAccuracy = 10.0;
    static constexpr Real kFloor = 0.1;

    Real start() const noexcept override;

  private:
    Real do_update(Real mu, const Subproblem &subproblem) noexcept override;
};

}
