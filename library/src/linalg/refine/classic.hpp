#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/judge.hpp"
#include "linalg/residual/krylov.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Classic final : public Refining
{
  private:
    void reserve(Index size, Index steps) override;
    Refinement do_refine(const Operator &a,
                         const Inverse &inverse,
                         std::span<const Real> b,
                         std::span<Real> x,
                         const Settings &settings,
                         Residual &residual,
                         Timing timing) override;
    Refinement do_settle(const Operator &a,
                         const Inverse &inverse,
                         std::span<const Real> b,
                         std::span<const Real> leeway,
                         std::span<Real> x,
                         const Settings &settings,
                         Residual &residual,
                         Timing timing) override;

    Judge judge_;
    Krylov krylov_;
    std::vector<Real> previous_;
};

}
