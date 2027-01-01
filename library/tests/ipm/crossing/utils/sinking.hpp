#pragma once

#include "core/numbers.hpp"
#include "quadratic.hpp"

#include <span>

namespace biyos::test
{

class Sinking final : public Quadratic
{
  public:
    using Quadratic::Quadratic;

    void rows(std::span<const Real> x, std::span<Real> values) override
    {
        Quadratic::rows(x, values);
        for (Real &value : values)
        {
            value -= depth_;
        }
        depth_ += fall;
        fall *= slowing;
    }

    Real fall = 0.0;
    Real slowing = 1.0;

  private:
    Real depth_ = 0.0;
};

}
