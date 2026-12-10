#pragma once

#include "core/numbers.hpp"
#include "ipm/barrier/barrier.hpp"

namespace biyos::ipm
{

class Centrality final : public Adaptive
{
  public:
    static constexpr Real kScale = 0.1;
    static constexpr Real kMargin = 0.05;
    static constexpr Real kCap = 2.0;
    static constexpr Real kExponent = 3.0;

    explicit Centrality(const Settings &settings);

  private:
    Real centering(Real average, const Subproblem &subproblem, Probe &probe) override;
};

}
