#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

class OptimalityGap final : public StoppingTest
{
  public:
    explicit OptimalityGap(const Lookup &lookup);

    Check check(const Record &record) const override;
    Real allowance(Real incumbent) const noexcept;
    bool closes(Real incumbent, Real bound) const noexcept;

  private:
    Band band_;
};

}
