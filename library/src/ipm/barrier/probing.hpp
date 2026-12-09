#pragma once

#include "core/numbers.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/block/blocks.hpp"

#include <span>
#include <vector>

namespace biyos::ipm
{

class Probing final : public Adaptive
{
  public:
    static constexpr Real kEfficiency = 1.1;

    Probing(const Settings &settings, Real power, bool safeguard);

  private:
    void do_prepare(const Blocks &blocks) override;
    Real centering(Real average, const Subproblem &subproblem, Probe &probe) override;
    Real efficiency(Real average, std::span<const Real> dw) const noexcept;

    Real power_;
    bool safeguard_;
    std::vector<Real> du_;
    std::vector<Real> u_;
    std::vector<Real> w_;
};

}
