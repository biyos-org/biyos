#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/start/start.hpp"

#include <span>
#include <vector>

namespace biyos::ipm
{

class LeastSquares final : public Start
{
  public:
    static constexpr Real kLargest = 1e3;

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
    bool estimated(const Form &form, const Values &values, const Iterate &iterate, Timing timing);

    const Blocks *blocks_ = nullptr;
    Kkt *kkt_ = nullptr;
    const Correction *correction_ = nullptr;
    Iterate unscaled_{Counts{}, 0};
    Iterate direction_{Counts{}, 0};
    Residuals residuals_{Counts{}, 0};
    std::vector<Real> hessian_;
};

}
