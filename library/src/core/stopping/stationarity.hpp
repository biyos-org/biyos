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

class RestorationStationarity final : public StoppingTest
{
  public:
    explicit RestorationStationarity(const Lookup &lookup);

    Check check(const Record &record) const override;

  private:
    Tolerances tolerances_;
};

class GapStationarity final : public StoppingTest
{
  public:
    explicit GapStationarity(const Lookup &lookup);

    Check check(const Record &record) const override;

  private:
    Tolerances tolerances_;
};

}
