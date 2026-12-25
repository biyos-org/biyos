#include "allocations.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "programs.hpp"
#include "relay.hpp"
#include "runner.hpp"
#include "simplex/outcome.hpp"
#include "simplex/ratio/ratio.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <span>

namespace
{

using biyos::Index;
using biyos::Lookup;
using biyos::Real;
using biyos::simplex::Ending;
using biyos::simplex::Limits;
using biyos::simplex::Outcome;
using biyos::simplex::Step;
using biyos::simplex::Window;
using biyos::test::allocations;
using biyos::test::at_least;
using biyos::test::Program;
using biyos::test::Relay;
using biyos::test::Runner;

constexpr Index kSize = 60;

Program covering()
{
    Program program;
    for (Index j = 0; j < kSize; ++j)
    {
        const Real slope = 1.0 + static_cast<Real>(j % 5);
        program.variables.push_back(
            {.cost = slope,
             .range = {.lower = 0.0, .upper = 2.0 + slope},
             .column = {{j, 2.0}, {(j + 1) % kSize, 1.0}, {(j + 7) % kSize, slope}}});
        program.rows.push_back({.range = at_least(3.0 + slope)});
    }
    return program;
}

struct Usage
{
    std::size_t made = 0;
    Index steps = 0;
};

class Meter final : public Relay
{
  public:
    Meter(const Lookup &lookup, Usage &usage) : Relay(lookup), usage_(usage) {}

    void reset(Window window) override
    {
        Relay::reset(window);
        last_.reset();
    }

    Step choose(std::span<const Real> values,
                std::span<const Real> direction,
                const Limits &limits,
                Real slope) override
    {
        const std::size_t now = allocations();
        if (last_)
        {
            usage_.made += now - *last_;
            ++usage_.steps;
        }
        last_ = now;
        return Relay::choose(values, direction, limits, slope);
    }

  private:
    Usage &usage_;
    std::optional<std::size_t> last_;
};

}

TEST(AllocationTest, Simplex)
{
    Usage usage;
    const auto meter = [&](const Lookup &lookup) { return std::make_unique<Meter>(lookup, usage); };
    Runner runner(biyos::Factory<biyos::simplex::Ratio>{meter});
    const Outcome outcome = runner.solve(covering());
    EXPECT_EQ(outcome.ending, Ending::Optimal);
    EXPECT_GT(usage.steps, kSize / 2);
    EXPECT_EQ(usage.made, 0U);
}
