#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/kkt.hpp"

#include <vector>

namespace biyos::ipm
{

class Multipliers
{
  public:
    static constexpr Real kLargest = 1e3;

    Multipliers(const Form &form, const Blocks &blocks, Kkt &kkt, const Correction &correction);

    void estimate(const Values &values, Iterate &iterate, Timing timing);

  private:
    bool solved(const Values &values, const Iterate &iterate, Timing timing);

    const Form &form_;
    const Blocks &blocks_;
    Kkt &kkt_;
    const Correction &correction_;
    Iterate unscaled_;
    Iterate direction_;
    Residuals residuals_;
    std::vector<Real> hessian_;
};

}
