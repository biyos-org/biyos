#pragma once

#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "simplex/ratio/flip.hpp"
#include "simplex/ratio/ratio.hpp"

#include <span>

namespace biyos::test
{

class Relay : public simplex::Ratio
{
  public:
    explicit Relay(const Lookup &lookup) : ratio_(lookup) {}

    void prepare(Index candidates) override { ratio_.prepare(candidates); }

    void reset(simplex::Window window) override { ratio_.reset(window); }

    simplex::Step choose(std::span<const Real> values,
                         std::span<const Real> direction,
                         const simplex::Limits &limits,
                         Real slope) override
    {
        return ratio_.choose(values, direction, limits, slope);
    }

  private:
    simplex::Flip ratio_;
};

}
