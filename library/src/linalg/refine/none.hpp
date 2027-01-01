#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"

#include <span>

namespace biyos::linalg
{

class Unrefined final : public Refining
{
  public:
    bool refines() const noexcept override;

  private:
    void reserve(Index size, Index steps) override;
    Refinement do_refine(const Operator &a,
                         const Inverse &inverse,
                         std::span<const Real> b,
                         std::span<Real> x,
                         const Settings &settings,
                         Residual &residual,
                         Timing timing) override;
};

}
