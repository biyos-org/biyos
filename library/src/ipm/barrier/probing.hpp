#pragma once

#include "core/numbers.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/block/blocks.hpp"

#include <vector>

namespace biyos::ipm
{

class Probing final : public Adaptive
{
  public:
    Probing(const Settings &settings, Real power);

  private:
    void do_prepare(const Blocks &blocks) override;
    Real centering(Real average, const Subproblem &subproblem, Probe &probe) override;

    Real power_;
    std::vector<Real> du_;
    std::vector<Real> u_;
    std::vector<Real> w_;
};

}
