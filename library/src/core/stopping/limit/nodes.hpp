#pragma once

#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

class NodeLimit final : public StoppingTest
{
  public:
    explicit NodeLimit(const Lookup &lookup);

    Check check(const Record &record) const override;

  private:
    Index limit_;
};

}
