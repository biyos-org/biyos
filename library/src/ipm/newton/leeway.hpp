#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"

namespace biyos::ipm
{

class Leeway
{
  public:
    static constexpr Real kShare = 0.5 * Barrier::kLinear;

    struct Grant
    {
        Residuals floor;
        Residuals share;
    };

    static Real shift(Real violation, Real multiplier) noexcept;

    Leeway(const Form &form, const Blocks &blocks, const Tolerances &tolerances);

    void measure(const Values &values, const Iterate &iterate) noexcept;
    const Grant &grant(const Residuals &residuals) noexcept;

  private:
    const Form &form_;
    const Blocks &blocks_;
    Tolerances tolerances_;
    Violation violation_;
    Residuals noise_;
    Grant granted_;
};

}
