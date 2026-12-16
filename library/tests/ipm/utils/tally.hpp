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
        ++requests_;
        return direction_;
    }

    ipm::Lengths lengths(const ipm::Iterate &, Real) override
    {
        ++requests_;
        return {};
    }

    Index requests() const noexcept { return requests_; }

  private:
    ipm::Iterate direction_{ipm::Counts{}, 0};
    Index requests_ = 0;
};

}
