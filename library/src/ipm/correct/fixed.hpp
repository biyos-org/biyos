#pragma once

#include "core/numbers.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/kkt/kkt.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"

#include <optional>

namespace biyos::ipm
{

class Fixed final : public Correction
{
  public:
    static constexpr Real kDelta = 1e-8;
    static constexpr Real kGrowth = 10.0;
    static constexpr Real kShrink = 1.0 / kGrowth;
    static constexpr Real kCeiling = 1e40;

    Delta first(Real mu) noexcept override;
    std::optional<Delta> retry(const linalg::Report &report,
                               const linalg::Inertia &expected,
                               Real mu) noexcept override;
    std::optional<Delta> stronger(Real mu) noexcept override;
    Delta retained(Delta delta) const noexcept override;

  private:
    void do_prepare(const linalg::LinearSolver::Capabilities &capabilities, bool definite) override;

    bool definite_ = false;
    Delta trial_{.w = kDelta, .c = kDelta};
};

}
