#pragma once

#include "core/numbers.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/step/step.hpp"

#include <span>

namespace biyos::ipm
{

class Boundary final : public Step
{
  public:
    static constexpr Real kFraction = 0.99;
    static constexpr Real kDeviation = 1e10;

  private:
    Lengths do_lengths(const Blocks &blocks,
                       std::span<const Real> u,
                       std::span<const Real> du,
                       std::span<const Real> w,
                       std::span<const Real> dw,
                       Real mu) const noexcept override;
    void do_reset(const Blocks &blocks,
                  std::span<const Real> u,
                  Real mu,
                  std::span<Real> w) const noexcept override;
};

}
