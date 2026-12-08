#pragma once

#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

class Complementarity final : public StoppingTest
{
  public:
    explicit Complementarity(const Lookup &lookup);

    Check check(const Record &record) const override;

  private:
    Tolerances tolerances_;
};

class LinearComplementarity final : public StoppingTest
{
  public:
    explicit LinearComplementarity(const Lookup &lookup);

    Check check(const Record &record) const override;

  private:
    Tolerances tolerances_;
};

}
