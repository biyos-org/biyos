#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/start/start.hpp"
#include "ipm/utils/multipliers.hpp"

#include <optional>
#include <span>

namespace biyos::ipm
{

class LeastSquares final : public Start
{
  private:
    void do_prepare(const Form &form,
                    const Blocks &blocks,
                    Kkt &kkt,
                    const Correction &correction) override;
    void do_point(const Form &form, std::span<Real> x) const noexcept override;
    void do_complete(const Form &form,
                     const Values &values,
                     Iterate &iterate,
                     Timing timing) override;

    std::optional<Multipliers> multipliers_;
};

}
