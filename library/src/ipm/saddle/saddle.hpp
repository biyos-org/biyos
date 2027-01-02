#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/saddle/curvature.hpp"
#include "ipm/step/step.hpp"
#include "ipm/utils/trial.hpp"

#include <optional>
#include <span>

namespace biyos::ipm
{

struct Corner
{
    Noisy objective{.value = kInfinity, .noise = 0.0};
    Real theta = 0.0;
    Real price = 0.0;

    Real charge(Real later) const noexcept;
};

class Saddle
{
  public:
    Saddle(Curvature curvature, Line &line, Step &step, const Iterate &iterate, Timing timing);

    void clear() noexcept;
    bool below(Real objective, Real margin) const noexcept;
    Real charge(Real theta) const noexcept;
    bool beaten(Real margin) const noexcept;
    std::optional<Accepted> descent(std::span<const Real> hessian, const Loose &loose, Real mu);

  private:
    Real aim(Real mu);
    std::optional<Accepted> search(const Measures &now, const Corner &from, Real gain, Real mu);

    Curvature curvature_;
    Line &line_;
    Step &step_;
    const Iterate &iterate_;
    Timing timing_;
    Iterate direction_;
    Corner corner_;
    Real reached_ = kInfinity;
};

}
