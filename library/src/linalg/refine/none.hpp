#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"

#include <span>

namespace biyos::linalg
{

class Unrefined final : public Refining
{
  private:
    void reserve(Index size) override;
    Refinement do_refine(const Operator &a,
                         LinearSolver &solver,
                         std::span<const Real> b,
                         std::span<Real> x,
                         const Settings &settings,
                         Residual &residual,
                         Timing timing) override;
};

}
