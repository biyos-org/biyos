#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/step/step.hpp"
#include "ipm/utils/trial.hpp"

namespace biyos::ipm
{

class NewtonProbe final : public Probe
{
  public:
    struct Origin
    {
        const Iterate &iterate;
        const Residuals &residuals;
    };

    NewtonProbe(Methods methods, Origin origin, Counts counts, Index duals, Timing timing);

    void clear() noexcept;
    const Iterate &direction(Real mu) override;
    Lengths lengths(const Iterate &direction, Real fraction) override;

  private:
    struct Sample
    {
        Real mu = 0.0;
        bool ready = false;
        Iterate direction;

        bool holds(Real at) const noexcept;
    };

    Sample &solved(Sample &sample, Real mu);
    Sample &combined(Real mu);

    Methods methods_;
    Origin origin_;
    Timing timing_;
    Sample first_;
    Sample second_;
    Sample combined_;
};

}
