#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/text/text.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/pair.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/pairs/pairs.hpp"
#include "ipm/pairs/penalty.hpp"
#include "ipm/solve.hpp"
#include "quadratic.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Deadline;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Stopping;
using biyos::TerminationStatus;
using biyos::text_of;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::ipm::Dynamic;
using biyos::ipm::Exit;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Outcome;
using biyos::ipm::Pair;
using biyos::ipm::Pairing;
using biyos::ipm::Problem;
using biyos::ipm::Ruling;
using biyos::test::Bound;
using biyos::test::Function;
using biyos::test::Quadratic;

constexpr Real kClosed = 1e-6;
constexpr Real kNear = 1e-6;
constexpr Real kSteep = 1e7;
constexpr Real kWeight = 1e3;
constexpr Real kUnit = 1e3;
constexpr Index kLimit = 60;
constexpr Pair kPair{.p = {.variable = 0}, .q = {.variable = 1}};

struct Scaled
{
    Function objective;
    std::vector<Real> solution;
};

const std::vector<Real> kStart{1.0, 1.0};
const std::vector<const char *> kBarriers{"monotone", "probing", "quality", "centrality"};

Real gap_at(const Iterate &iterate)
{
    return (std::min)(iterate.x[0], iterate.x[1]);
}

class Closed final : public Exit
{
  public:
    Ruling judge(const Iterate &iterate) override
    {
        return {.accepted = gap_at(iterate) <= kClosed};
    }
};

Function pulled(Real weight)
{
    return {.linear = {-20.0 * weight, -20.0 * weight},
            .quadratic = {10.0 * weight, 0.0, 0.0, 20.0 * weight}};
}

Function rescaled(Function objective)
{
    for (Real &entry : objective.linear)
    {
        entry *= kWeight / kUnit;
    }
    for (Real &entry : objective.quadratic)
    {
        entry *= kWeight / (kUnit * kUnit);
    }
    return objective;
}

Quadratic above(const Function &objective)
{
    const std::vector<Bound> variables(objective.linear.size(), {.lower = 0.0, .upper = kInfinity});
    return {objective, variables, {}};
}

class EquilibriumTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        const auto keep = [this](const Event &event) { note(event); };
        env.events().add_hook(EventKind::Message, EventLevel::Debug, keep);
    }

    void note(const Event &event)
    {
        if (event.text == "pair penalty raised")
        {
            penalties.push_back(event.fields.at(0).value);
        }
    }

    Outcome solve(const Function &objective,
                  const std::vector<Real> &start = kStart,
                  const std::vector<Pair> &pairs = {kPair})
    {
        Quadratic inner = above(objective);
        const std::unique_ptr<Pairing> brick = env.registry().select<Pairing>(lookup);
        return run(brick->prepare(inner, pairs, Tolerances(lookup), timing), start);
    }

    Outcome run(Problem &problem, const std::vector<Real> &start)
    {
        penalties.clear();
        Form form = Form::build(problem, lookup, timing);
        const Deadline deadline(lookup, env.clock(), env.interrupt());
        Closed referee;
        return biyos::ipm::solve(form,
                                 {.start = start},
                                 env.registry(),
                                 lookup,
                                 Stopping::Kkt,
                                 deadline,
                                 timing,
                                 &referee);
    }

    Env env;
    Options options{env};
    Lookup lookup{options};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    std::vector<std::string> penalties;
};

}

TEST_F(EquilibriumTest, Strong)
{
    for (const char *barrier : kBarriers)
    {
        SCOPED_TRACE(barrier);
        options.set_string(Option::IpmBarrier, barrier);
        const Outcome outcome = solve(pulled(1.0));
        EXPECT_EQ(outcome.report.status, TerminationStatus::LocallySolved);
        EXPECT_EQ(outcome.report.claim, Claim::Local);
        EXPECT_NEAR(outcome.iterate.x[0], 2.0, kNear);
        EXPECT_NEAR(outcome.iterate.x[1], 0.0, kNear);
        EXPECT_FALSE(penalties.empty());
    }
}

TEST_F(EquilibriumTest, Multipliers)
{
    const Outcome outcome = solve(pulled(1.0));
    ASSERT_FALSE(penalties.empty());
    const Real penalty = std::stod(penalties.back());
    EXPECT_NEAR(outcome.iterate.w[0], 0.0, 1e-4);
    EXPECT_NEAR(outcome.iterate.w[1], -20.0 + 2.0 * penalty, 1e-4);
}

TEST_F(EquilibriumTest, Biactive)
{
    for (const char *barrier : kBarriers)
    {
        SCOPED_TRACE(barrier);
        options.set_string(Option::IpmBarrier, barrier);
        const Outcome outcome = solve({.linear = {0.0, 0.0}, .quadratic = {2.0, 0.0, 0.0, 2.0}});
        EXPECT_EQ(outcome.report.claim, Claim::Local);
        EXPECT_LE(gap_at(outcome.iterate), kClosed);
    }
}

TEST_F(EquilibriumTest, Needless)
{
    for (const char *barrier : kBarriers)
    {
        SCOPED_TRACE(barrier);
        options.set_string(Option::IpmBarrier, barrier);
        const Function pushed{.linear = {1.0, 3.0}, .quadratic = {1.0, 0.0, 0.0, 2.0}};
        const Outcome outcome = solve(pushed, {10.0, 10.0});
        EXPECT_EQ(outcome.report.claim, Claim::Local);
        EXPECT_NEAR(outcome.iterate.x[0], 0.0, kNear);
        EXPECT_NEAR(outcome.iterate.x[1], 0.0, kNear);
        EXPECT_TRUE(penalties.empty());
    }
}

TEST_F(EquilibriumTest, Unbounded)
{
    const Function saddle{.linear = {1.0, 1.0}, .quadratic = {2.0, -4.0, -4.0, 2.0}};
    for (const char *barrier : kBarriers)
    {
        SCOPED_TRACE(barrier);
        options.set_string(Option::IpmBarrier, barrier);
        const Outcome outcome = solve(saddle, {3.0, 3.0});
        EXPECT_EQ(outcome.report.claim, Claim::Local);
        EXPECT_NEAR(outcome.iterate.x[0], 0.0, kNear);
        EXPECT_NEAR(outcome.iterate.x[1], 0.0, kNear);
        EXPECT_FALSE(penalties.empty());
    }
}

TEST_F(EquilibriumTest, Beside)
{
    const Function costly{.linear = {-0.2, -0.2, 1e3},
                          .quadratic = {0.1, 0.0, 0.0, 0.0, 0.1, 0.0, 0.0, 0.0, 0.0}};
    for (const char *barrier : kBarriers)
    {
        SCOPED_TRACE(barrier);
        options.set_string(Option::IpmBarrier, barrier);
        const Outcome outcome = solve(costly, {3.0, 0.3, 1.0});
        EXPECT_EQ(outcome.report.claim, Claim::Local);
        EXPECT_NEAR(outcome.iterate.x[0] + outcome.iterate.x[1], 2.0, kNear);
        EXPECT_LE(gap_at(outcome.iterate), kClosed);
        EXPECT_TRUE(penalties.empty());
    }
}

TEST_F(EquilibriumTest, Rescaled)
{
    const std::vector<Scaled> cases{
        {.objective = {.linear = {-1.0, -1.0, 4.0},
                       .quadratic = {13.0, 4.0, -6.0, 4.0, 7.0, -1.0, -6.0, -1.0, 10.0}},
         .solution = {kUnit / 13.0, 0.0}},
        {.objective = {.linear = {1.0, -4.0, 3.0},
                       .quadratic = {9.0, 2.0, 2.0, 2.0, 10.0, 7.0, 2.0, 7.0, 7.0}},
         .solution = {0.0, 0.4 * kUnit}},
    };
    for (const char *barrier : kBarriers)
    {
        options.set_string(Option::IpmBarrier, barrier);
        for (const auto &[objective, solution] : cases)
        {
            SCOPED_TRACE(barrier + text_of(solution[0]));
            const Outcome outcome = solve(rescaled(objective), std::vector<Real>(3, kUnit));
            EXPECT_EQ(outcome.report.claim, Claim::Local);
            EXPECT_NEAR(outcome.iterate.x[0], solution[0], kNear * kUnit);
            EXPECT_NEAR(outcome.iterate.x[1], solution[1], kNear * kUnit);
            EXPECT_TRUE(penalties.empty());
        }
    }
}

TEST_F(EquilibriumTest, Unpaired)
{
    for (const char *barrier : kBarriers)
    {
        SCOPED_TRACE(barrier);
        options.set_string(Option::IpmBarrier, barrier);
        Quadratic bare = above(pulled(1.0));
        const Outcome expected = run(bare, kStart);
        const Outcome outcome = solve(pulled(1.0), kStart, {});
        EXPECT_EQ(outcome.iterations, expected.iterations);
        EXPECT_EQ(outcome.iterate.x, expected.iterate.x);
        EXPECT_EQ(outcome.iterate.w, expected.iterate.w);
        EXPECT_TRUE(penalties.empty());
    }
}

TEST_F(EquilibriumTest, Capped)
{
    options.set_int(Option::IterationLimit, kLimit);
    const Outcome outcome = solve(pulled(kSteep));
    EXPECT_EQ(outcome.report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_LT(outcome.iterations, kLimit);
    EXPECT_GT(gap_at(outcome.iterate), kClosed);
    EXPECT_EQ(penalties.back(), text_of(Dynamic::kCap));
}
