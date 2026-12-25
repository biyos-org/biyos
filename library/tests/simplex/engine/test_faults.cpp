#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "programs.hpp"
#include "relay.hpp"
#include "runner.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/outcome.hpp"
#include "simplex/pricing/dse.hpp"
#include "simplex/pricing/pricing.hpp"
#include "simplex/ratio/ratio.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Factory;
using biyos::Index;
using biyos::Lookup;
using biyos::Real;
using biyos::to_index;
using biyos::simplex::Ending;
using biyos::simplex::Limits;
using biyos::simplex::Outcome;
using biyos::simplex::Pivot;
using biyos::simplex::Pricing;
using biyos::simplex::Ratio;
using biyos::simplex::Step;
using biyos::test::at_least;
using biyos::test::expect_optimal;
using biyos::test::kPositive;
using biyos::test::kUnbounded;
using biyos::test::Program;
using biyos::test::Relay;
using biyos::test::Runner;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kTiny = 1e-15;

using Change = std::function<Step(std::span<const Real> direction, Step step)>;

class Altered final : public Relay
{
  public:
    Altered(const Lookup &lookup, Change change) : Relay(lookup), change_(std::move(change)) {}

    Step choose(std::span<const Real> values,
                std::span<const Real> direction,
                const Limits &limits,
                Real slope) override
    {
        return change_(direction, Relay::choose(values, direction, limits, slope));
    }

  private:
    Change change_;
};

class Light final : public Pricing
{
  public:
    bool needs_tau() const noexcept override { return pricing_.needs_tau(); }

    void reset(Index rows) override { pricing_.reset(rows); }

    void restart(Index position) override { pricing_.restart(position); }

    std::optional<Index> select(std::span<const Real> infeasibilities) const override
    {
        return pricing_.select(infeasibilities);
    }

    void update(const Pivot &pivot) override { pricing_.update(pivot); }

    std::span<const Real> weights() const noexcept override
    {
        const std::span<const Real> weights = pricing_.weights();
        weights_.assign(weights.begin(), weights.end());
        for (Real &weight : weights_)
        {
            weight *= 0x1p-20;
        }
        return weights_;
    }

  private:
    biyos::simplex::Dse pricing_;
    mutable std::vector<Real> weights_;
};

const Program kPair{
    .variables = {{.cost = 1.0, .range = kPositive, .column = {{0, kTiny}, {1, 1.0}}},
                  {.cost = 0.5, .range = kPositive, .column = {{0, 1.0}, {1, 1.0}}}},
    .rows = {{.range = at_least(3.0)}, {.range = at_least(2.0)}},
};

const Program kSingle{
    .variables = {{.cost = 1.0, .range = kPositive, .column = {{0, kTiny}, {1, 1.0}}},
                  {.cost = 1.0, .range = kPositive, .column = {{0, 1.0}}}},
    .rows = {{.range = at_least(3.0)}, {.range = kUnbounded}},
};

Runner altered(Change change)
{
    const auto make = [change = std::move(change)](const Lookup &lookup)
    { return std::make_unique<Altered>(lookup, change); };
    return Runner(Factory<Ratio>(make));
}

struct Tiniest
{
    int &taken;

    Step operator()(std::span<const Real> direction, Step step) const
    {
        for (std::size_t j = 0; j < direction.size(); ++j)
        {
            const Real size = std::abs(direction[j]);
            if (size > 0.0 && size < 1e-9)
            {
                step.block = to_index(j);
                step.length = 0.0;
                ++taken;
            }
        }
        return step;
    }
};

}

TEST(EngineTest, Refused)
{
    int taken = 0;
    const Outcome outcome = altered(Tiniest{taken}).solve(kPair);
    EXPECT_GE(taken, 2);
    EXPECT_GE(outcome.record.kept, 1);
    expect_optimal(kPair, outcome);
}

TEST(EngineTest, Cornered)
{
    int taken = 0;
    const Outcome outcome = altered(Tiniest{taken}).solve(kSingle);
    EXPECT_GE(taken, 2);
    EXPECT_EQ(outcome.record.kept, 1);
    EXPECT_EQ(outcome.ending, Ending::Undecided);
    expect_optimal(kSingle, Runner().solve(kSingle));
}

TEST(EngineTest, Skewed)
{
    int taken = 0;
    const auto skew = [&taken](std::span<const Real>, Step step)
    {
        step.length = taken++ == 0 ? kNan : step.length;
        return step;
    };
    const Outcome outcome = altered(skew).solve(kPair);
    EXPECT_GT(taken, 0);
    expect_optimal(kPair, outcome);
}

TEST(EngineTest, Spoiled)
{
    for (const Real constant : {kNan, biyos::kInfinity, -biyos::kInfinity})
    {
        Program program = kPair;
        program.rows[1].constant = constant;
        EXPECT_EQ(Runner().solve(program).ending, Ending::Undecided);
    }
}

TEST(EngineTest, Extreme)
{
    Program program = kPair;
    program.variables[0].column = {{0, 1e200}, {1, 1e200}};
    program.variables[1].column = {{0, 1e-200}, {1, 1e200}};
    program.rows[0].range = at_least(1e250);
    program.rows[1].range = at_least(1e300);
    const Outcome outcome = Runner().solve(program);
    EXPECT_NE(outcome.ending, Ending::Infeasible);
    EXPECT_NE(outcome.ending, Ending::DualInfeasible);
}

TEST(EngineTest, Weighed)
{
    EXPECT_NEAR(Runner().solve(kPair).record.drift, 1.0, 1e-12);
    const auto light = [](const Lookup &) { return std::make_unique<Light>(); };
    const Outcome outcome = Runner(Factory<Pricing>(light)).solve(kPair);
    expect_optimal(kPair, outcome);
    EXPECT_GE(outcome.record.drift, 0x1p20);
}
