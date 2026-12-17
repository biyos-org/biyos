#pragma once

#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

class Certificate final : public StoppingTest
{
  public:
    explicit Certificate(const Lookup &lookup);

    Check check(const Record &record) const override;

  private:
    Tolerances tolerances_;
};

}
