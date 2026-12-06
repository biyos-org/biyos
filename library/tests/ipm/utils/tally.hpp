#pragma once

#include "core/numbers.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/step/step.hpp"

namespace biyos::test
{

class Tally final : public ipm::Probe
{
  public:
    const ipm::Iterate &direction(Real) override
    {
        ++calls_;
        return direction_;
    }

    ipm::Lengths lengths(const ipm::Iterate &, Real) override
    {
        ++calls_;
        return {};
    }

    Index calls() const noexcept { return calls_; }

  private:
    ipm::Iterate direction_{ipm::Counts{}, 0};
    Index calls_ = 0;
};

}
