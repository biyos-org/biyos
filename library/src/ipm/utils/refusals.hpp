#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "ipm/globalize/globalize.hpp"

namespace biyos::ipm
{

struct Refusal
{
    Measures measures;
    Real shift = 0.0;
};

class Refusals
{
  public:
    void clear() noexcept;
    bool yield(const Refusal &refusal, Real mu) noexcept;

  private:
    Measures last_{.objective = kInfinity};
    Real shift_ = 0.0;
};

}
