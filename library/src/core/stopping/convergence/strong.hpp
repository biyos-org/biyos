#pragma once

#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

class Strong final : public StoppingTest
{
  public:
    explicit Strong(const Lookup &lookup);

    Check check(const Record &record) const override;

  private:
    Tolerances tolerances_;
};

class GapStrong final : public StoppingTest
{
  public:
    explicit GapStrong(const Lookup &lookup);

    Check check(const Record &record) const override;

  private:
    Tolerances tolerances_;
};

}
