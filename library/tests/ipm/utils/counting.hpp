#pragma once

#include "core/numbers.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/iterate.hpp"

namespace biyos::test
{

class Counting final : public ipm::Exit
{
  public:
    explicit Counting(Index after) : after_(after) {}

    ipm::Ruling judge(const ipm::Iterate &) override { return {.accepted = ++runs == after_}; }

    Index runs = 0;

  private:
    Index after_;
};

}
