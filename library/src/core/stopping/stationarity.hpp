#pragma once

#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

class Stationarity final : public StoppingTest
{
  public:
    explicit Stationarity(const Lookup &lookup);

    Check check(const Record &record) const override;

  private:
    Tolerances tolerances_;
};

class LinearStationarity final : public StoppingTest
{
  public:
    explicit LinearStationarity(const Lookup &lookup);

    Check check(const Record &record) const override;

  private:
    Tolerances tolerances_;
};

}
