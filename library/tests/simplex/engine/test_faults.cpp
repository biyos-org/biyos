#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "programs.hpp"
#include "runner.hpp"
#include "simplex/outcome.hpp"
#include "simplex/pricing/dse.hpp"
#include "simplex/pricing/pricing.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace
{

using biyos::Factory;
using biyos::Index;
using biyos::Lookup;
using biyos::Real;
using biyos::simplex::Ending;
using biyos::simplex::Outcome;
using biyos::simplex::Pivot;
using biyos::simplex::Pricing;
using biyos::test::at_least;
using biyos::test::expect_optimal;
using biyos::test::kPositive;
using biyos::test::Program;
using biyos::test::Runner;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kTiny = 1e-15;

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
