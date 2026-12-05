#pragma once

#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

class Deadline final : public StoppingTest
{
  public:
    Check check(const Record &record) const override;
};

}
