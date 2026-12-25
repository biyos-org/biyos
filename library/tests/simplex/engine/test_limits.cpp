#include "core/basis/status.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/interrupt.hpp"
#include "programs.hpp"
#include "random.hpp"
#include "relay.hpp"
#include "runner.hpp"
#include "sampling.hpp"
#include "simplex/form/form.hpp"
#include "simplex/outcome.hpp"
#include "simplex/ratio/ratio.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>

namespace
{

using biyos::Factory;
using biyos::Index;
using biyos::Interrupt;
using biyos::Lookup;
using biyos::Real;
using biyos::TerminationStatus;
using biyos::basis::Status;
using biyos::simplex::Bounds;
using biyos::simplex::Ending;
using biyos::simplex::Limits;
using biyos::simplex::Outcome;
using biyos::simplex::Ratio;
using biyos::simplex::Step;
using biyos::test::at_least;
using biyos::test::at_most;
using biyos::test::Engine;
using biyos::test::exactly;
using biyos::test::expect_optimal;
using biyos::test::form_of;
using biyos::test::kPositive;
using biyos::test::kUnbounded;
using biyos::test::Program;
using biyos::test::random_program;
using biyos::test::Relay;
using biyos::test::residual_of;
using biyos::test::Runner;

constexpr int kPrograms = 100;
constexpr std::uint64_t kSeed = 6;

const Program kFar{
    .variables = {{.cost = 1.0, .range = at_least(100.0), .column = {{0, 1.0}, {1, 1.0}}},
                  {.cost = -1.0, .range = at_least(-300.0), .column = {{0, -1.0}, {1, 2.0}}},
                  {.cost = -2.0, .range = kPositive, .column = {{0, 1.0}, {1, 1.0}}}},
    .rows = {{.range = {.lower = -900.0, .upper = 700.0}, .constant = 50.0},
             {.range = at_most(800.0), .constant = -20.0}},
};

const Program kSkewed{
    .variables = {{.cost = 0.0, .range = kUnbounded, .column = {{0, 0.1}, {1, 0.3}, {2, 0.7}}},
                  {.cost = 0.0, .range = kUnbounded, .column = {{0, 0.2}, {1, 0.9}, {2, 0.4}}}},
    .rows = {{.range = exactly(1.0)}, {.range = exactly(2.0)}, {.range = exactly(9.0)}},
};

const Program kSliding{
    .variables = {{.cost = 0.0, .range = kUnbounded, .column = {{0, 0.1}}},
                  {.cost = -1.0, .range = kPositive, .column = {{0, -0.3}}}},
    .rows = {{.range = exactly(0.0)}},
};

class Stopper final : public Relay
{
  public:
    Stopper(const Lookup &lookup, Interrupt &interrupt) : Relay(lookup), interrupt_(interrupt) {}

    Step choose(std::span<const Real> values,
                std::span<const Real> direction,
                const Limits &limits,
                Real slope) override
    {
        interrupt_.request();
        return Relay::choose(values, direction, limits, slope);
    }

  private:
    Interrupt &interrupt_;
};

Real rested(const Bounds &bounds, std::size_t j, Status side)
{
    const Real end = side == Status::Lower ? bounds.lower[j] : bounds.upper[j];
    return side == Status::Zero ? 0.0 : end;
}

void expect_settled(const Program &program, const Outcome &outcome)
{
    const Bounds bounds = form_of(program).bounds;
    for (std::size_t j = 0; j < bounds.lower.size(); ++j)
    {
        const Status side = outcome.basis.statuses()[j];
        const Real reduced = outcome.point.d[j];
        if (side == Status::Basic)
        {
            EXPECT_NEAR(reduced, 0.0, 1e-12) << j;
        }
        else
        {
            EXPECT_EQ(outcome.point.x[j], rested(bounds, j, side)) << j;
        }
    }
    EXPECT_LE(residual_of(program, outcome.point).values, 1e-9);
}

void expect_halted(const Program &program, Index limit)
{
    const Outcome outcome = Runner().solve(program, {.iterations = limit});
    EXPECT_EQ(outcome.ending, Ending::Stopped);
    EXPECT_EQ(outcome.status, TerminationStatus::IterationLimit);
    EXPECT_EQ(outcome.record.iterations, limit);
    expect_settled(program, outcome);
}

Outcome signalled(const Program &program, Index iterations)
{
    Interrupt *interrupt = nullptr;
    const auto make = [&interrupt](const Lookup &lookup)
    { return std::make_unique<Stopper>(lookup, *interrupt); };
    Runner runner{Factory<Ratio>(make)};
    interrupt = &runner.env().interrupt();
    Outcome start = Runner().solve(program, {.iterations = iterations});
    Outcome outcome = runner.solve(form_of(program), std::move(start.basis));
    EXPECT_EQ(outcome.ending, Ending::Stopped);
    EXPECT_EQ(outcome.status, TerminationStatus::UserStop);
    return outcome;
}

}

TEST(EngineTest, Halted)
{
    Engine engine(kSeed);
    Index openings = 0;
    Index closings = 0;
    for (int k = 0; k < kPrograms; ++k)
    {
        const Program program = random_program(engine, 6);
        const Outcome whole = Runner().solve(program);
        const Index iterations = whole.record.iterations;
        openings = (std::max)(openings, whole.record.opening);
        closings = (std::max)(closings, iterations - whole.record.opening);
        for (Index limit = 0; limit < iterations; ++limit)
        {
            expect_halted(program, limit);
        }
        const Outcome enough = Runner().solve(program, {.iterations = iterations});
        EXPECT_EQ(enough.ending, whole.ending);
        EXPECT_EQ(enough.point.x, whole.point.x);
        ASSERT_FALSE(HasFailure()) << "program " << k;
    }
    EXPECT_GT(openings, 2);
    EXPECT_GT(closings, 2);
}

TEST(EngineTest, Resumed)
{
    const Outcome whole = Runner().solve(kFar);
    const Outcome half = Runner().solve(kFar, {.iterations = whole.record.iterations - 1});
    const Outcome rest = Runner().solve(form_of(kFar), half.basis);
    expect_optimal(kFar, rest);
    EXPECT_LE(rest.record.iterations, 1);
}

TEST(EngineTest, Signalled)
{
    const Outcome outcome = signalled(kFar, 0);
    EXPECT_EQ(outcome.record.iterations, 1);
    expect_settled(kFar, outcome);
}

TEST(EngineTest, Proof)
{
    const Outcome blocked = Runner().solve(kSkewed);
    EXPECT_EQ(blocked.ending, Ending::Infeasible);
    EXPECT_EQ(signalled(kSkewed, blocked.record.iterations).record.iterations, 0);
    EXPECT_EQ(Runner().solve(kSliding).ending, Ending::DualInfeasible);
    EXPECT_EQ(signalled(kSliding, 0).record.iterations, 1);
}
