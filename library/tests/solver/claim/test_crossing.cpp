#include "biyos/biyos.h"
#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "edges.hpp"
#include "equilibrium.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/step/step.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::Option;
using biyos::Real;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::Tolerances;
using biyos::ipm::Accepted;
using biyos::ipm::Globalization;
using biyos::ipm::Lengths;
using biyos::ipm::Setup;
using biyos::ipm::Trial;
using biyos::solver::Result;
using biyos::stopping::check_of;
using biyos::stopping::kFeasibility;
using biyos::stopping::kIterations;
using biyos::stopping::threshold_of;
using biyos::stopping::Verdict;
using biyos::test::continuous;
using biyos::test::distance;
using biyos::test::Equilibrium;
using biyos::test::field_of;
using biyos::test::model_of;
using biyos::test::Row;

constexpr Real kPrice = 1e5;
constexpr Real kApart = 5e-9;
constexpr int kTaken = 3;
constexpr std::array kPresets{BIYOS_STOP_AUTO, BIYOS_STOP_GAP};
constexpr std::string_view kBack =
    "the bounds the point crosses move back within the gap tolerance";
constexpr std::string_view kMoved =
    "the sides move within the feasibility tolerance and the solve restarts";
constexpr std::string_view kLeft =
    "the convergence tests leave out the gain from bounds missed within tolerance";

class Blocking final : public Globalization
{
  public:
    explicit Blocking(const bool &blocked) : blocked_(blocked) {}

  private:
    void do_prepare(const Setup &) override {}
    std::optional<Accepted> do_accept(Trial &, Lengths lengths, Real) override
    {
        if (blocked_ && taken_ == kTaken)
        {
            return std::nullopt;
        }
        ++taken_;
        return Accepted{.lengths = lengths};
    }
    void do_reset() noexcept override {}

    const bool &blocked_;
    int taken_ = 0;
};

std::unique_ptr<Globalization> make_blocking(const bool &blocked, const Lookup &)
{
    return std::make_unique<Blocking>(blocked);
}

struct Known
{
    Model model;
    Real optimum;
};

Row convex_at(Index j)
{
    return {.function = {.linear = {{.variable = j, .coefficient = 1.0},
                                    {.variable = j + 1, .coefficient = -2.0},
                                    {.variable = j + 2, .coefficient = 1.0}}}};
}

Known sequence()
{
    constexpr Index kCount = 100;
    constexpr Real kBend = 2e-4;
    Equilibrium problem;
    std::vector<Real> target;
    for (Index j = 0; j < kCount; ++j)
    {
        const Real at = j;
        target.push_back(-kBend * at * at);
        problem.variables.push_back(continuous(-kInfinity, kInfinity));
    }
    for (Index j = 0; j + 2 < kCount; ++j)
    {
        problem.rows.push_back(convex_at(j));
    }
    problem.objective = distance(target);
    const Real n = kCount;
    const Real spread = n * (n * n - 1.0) * (n * n - 4.0) / 180.0;
    return {.model = model_of(problem), .optimum = kBend * kBend * spread};
}

Equilibrium priced(Real total)
{
    return {.variables = {continuous(0.0, kInfinity), continuous(0.0, kInfinity)},
            .objective = {.constant = -kPrice * total,
                          .linear = {{.variable = 0, .coefficient = kPrice},
                                     {.variable = 1, .coefficient = kPrice}}},
            .rows = {{.function = {.linear = {{.variable = 0, .coefficient = 1.0},
                                              {.variable = 1, .coefficient = 1.0}}},
                      .lower = total}}};
}

Row order(Index small, Index large)
{
    return {.function = {.linear = {{.variable = large, .coefficient = 1.0},
                                    {.variable = small, .coefficient = -1.0}}}};
}

Known covered()
{
    return {.model = model_of(priced(1.0)), .optimum = 0.0};
}

Known pinched()
{
    Equilibrium problem = priced(2.0);
    problem.rows.push_back(order(0, 1));
    problem.rows.push_back(order(1, 0));
    return {.model = model_of(problem), .optimum = 0.0};
}

Model vacant()
{
    Equilibrium problem = priced(1.0);
    Row below = problem.rows.front();
    below.lower = -kInfinity;
    below.upper = 1.0 - kApart;
    problem.rows.push_back(below);
    return model_of(problem);
}

Model pinned(Real price)
{
    const std::vector<biyos::LinearTerm> unit{{.variable = 0, .coefficient = 1.0}};
    return model_of(
        {.variables = {continuous(-kInfinity, kInfinity)},
         .objective = {.constant = -price, .linear = {{.variable = 0, .coefficient = price}}},
         .rows = {{.function = {.linear = unit}, .lower = 1.0},
                  {.function = {.linear = unit}, .upper = 1.0 - kApart}}});
}

Row between(Real first, Real second, Real lower, Real upper)
{
    return {.function = {.linear = {{.variable = 0, .coefficient = first},
                                    {.variable = 1, .coefficient = second}}},
            .lower = lower,
            .upper = upper};
}

Known steep()
{
    const Equilibrium problem{
        .variables = {continuous(-kInfinity, kInfinity), continuous(-kInfinity, kInfinity)},
        .objective = {.constant = 1.0,
                      .linear = {{.variable = 0, .coefficient = 1.0},
                                 {.variable = 1, .coefficient = -2.0}},
                      .quadratic = {{.row = 1, .column = 1, .coefficient = 1.0}}},
        .relations = {{.function = {.linear = {{.variable = 0, .coefficient = 0.1}}},
                       .multiplier = {.constant = -100.0,
                                      .linear = {{.variable = 1, .coefficient = 200.0}}}}}};
    return {.model = model_of(problem), .optimum = 0.0};
}

Model widened(const Equilibrium &problem, Index row, Real relative)
{
    Model model = model_of(problem);
    model.set_tolerances(Family::Constraint,
                         std::array{row},
                         std::array{0.0},
                         std::array{relative});
    return model;
}

Model fixed()
{
    constexpr Real kFixed = -165.76891686496708;
    Equilibrium problem{
        .variables = {continuous(-1.0, 0.0), continuous(0.0, 1.0), continuous(kFixed, kFixed)},
        .objective = {
            .linear = {{.variable = 0, .coefficient = -1.0}, {.variable = 1, .coefficient = 4.0}}}};
    problem.rows = {
        {.function = {.linear = {{.variable = 0, .coefficient = -0.01},
                                 {.variable = 2, .coefficient = -0.0402}}},
         .lower = 6.66782,
         .upper = 6.67},
        {.function = {.linear = {{.variable = 1, .coefficient = -1.0},
                                 {.variable = 2, .coefficient = 8034.220167}}},
         .lower = -kInfinity,
         .upper = -1331823.975},
    };
    return widened(problem, 0, 8e-4);
}

Model chained()
{
    Equilibrium problem{.variables = {continuous(-kInfinity, 0.34),
                                      continuous(-kInfinity, 1.0),
                                      continuous(-kInfinity, 0.0),
                                      continuous(-kInfinity, 0.1979277)},
                        .objective = {.linear = {{.variable = 2, .coefficient = 1.0}}}};
    problem.rows = {
        {.function = {.linear = {{.variable = 0, .coefficient = -200.0},
                                 {.variable = 1, .coefficient = 33000.0},
                                 {.variable = 2, .coefficient = 1.0}}},
         .lower = 11.0},
        between(-1132.94, 40.0, -kInfinity, -380.693),
        {.function = {.linear = {{.variable = 0, .coefficient = -17.3008},
                                 {.variable = 3, .coefficient = 282.9015}}},
         .lower = 50.17913},
    };
    return widened(problem, 2, 2e-6);
}

Model distant()
{
    Equilibrium problem{
        .variables = {continuous(-kInfinity, kInfinity), continuous(-kInfinity, 40.0)},
        .objective = {.linear = {{.variable = 0, .coefficient = -5.2},
                                 {.variable = 1, .coefficient = 9.109}}}};
    problem.rows = {
        between(0.7047718358182616, 1552.8615091967272, 56798.98, 56798.98),
        between(-1.1502642445e-07, -0.000253443878, -0.009, 0.004),
        between(-0.0021329729880762596, -4.699693553296401, -169.0, kInfinity),
    };
    return model_of(problem);
}

class CrossingTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.events().add_hook(EventKind::Message, EventLevel::Info, count());
        env.events().add_hook(EventKind::Message, EventLevel::Warning, read());
        env.options().set_bool(Option::Presolve, false);
        env.registry().add<Globalization>("blocking",
                                          {},
                                          std::bind_front(make_blocking, std::cref(blocked)));
    }

    biyos::Hook count()
    {
        return [this](const Event &event)
        {
            rounds += event.text == kBack ? 1 : 0;
            restarts += event.text == kMoved ? 1 : 0;
            blocked = blocked && event.text != kMoved;
        };
    }

    biyos::Hook read()
    {
        return [this](const Event &event)
        {
            if (event.text == kLeft)
            {
                gains.push_back(std::stod(field_of(event, "gain")));
                allowed = std::stod(field_of(event, "tol"));
            }
        };
    }

    Result solve(const Model &model)
    {
        blocked = true;
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session);
    }

    void expect_reached(const Known &known)
    {
        const Lookup lookup(env.options());
        const Tolerances tolerances(lookup);
        for (const int preset : kPresets)
        {
            SCOPED_TRACE(preset);
            env.options().set_int(Option::Stopping, preset);
            const Result result = solve(known.model);
            const Real scale = (std::max)(1.0, std::abs(known.optimum));
            EXPECT_GE(result.claim, Claim::Local);
            EXPECT_NEAR(result.objective, known.optimum, threshold_of(scale, tolerances.gap()));
        }
        EXPECT_GT(rounds, 0);
        EXPECT_TRUE(gains.empty());
    }

    void expect_lasting(const Known &known)
    {
        const int whole = Lookup(env.options()).get_int(Option::IterationLimit);
        const int last = static_cast<int>(check_of(solve(known.model).report, kIterations).value);
        bool answered = false;
        for (int limit = 1; limit <= last; ++limit)
        {
            SCOPED_TRACE(limit);
            env.options().set_int(Option::IterationLimit, limit);
            const bool claimed = solve(known.model).claim != Claim::None;
            EXPECT_TRUE(claimed || !answered);
            answered = claimed;
        }
        EXPECT_TRUE(answered);
        env.options().set_int(Option::IterationLimit, whole);
    }

    Env env;
    bool blocked = true;
    int rounds = 0;
    int restarts = 0;
    std::vector<Real> gains;
    Real allowed = 0.0;
};

}

TEST_F(CrossingTest, Sequence)
{
    expect_reached(sequence());
}

TEST_F(CrossingTest, Linear)
{
    expect_reached(covered());
}

TEST_F(CrossingTest, Pinched)
{
    expect_reached(pinched());
}

TEST_F(CrossingTest, Steep)
{
    expect_reached(steep());
}

TEST_F(CrossingTest, Interrupted)
{
    for (const int preset : kPresets)
    {
        SCOPED_TRACE(preset);
        env.options().set_int(Option::Stopping, preset);
        expect_lasting(sequence());
        expect_lasting(covered());
        expect_lasting(pinched());
    }
}

TEST_F(CrossingTest, Restarted)
{
    env.options().set_string(Option::IpmGlobalize, "blocking");
    expect_lasting(covered());
    EXPECT_GT(restarts, 0);
    EXPECT_FALSE(gains.empty());
}

TEST_F(CrossingTest, Left)
{
    const Model model = covered().model;
    const Real gap = Tolerances(Lookup(env.options())).gap().relative;
    const int last = static_cast<int>(check_of(solve(model).report, kIterations).value);
    std::size_t warned = 0;
    for (int limit = 1; limit <= last; ++limit)
    {
        SCOPED_TRACE(limit);
        env.options().set_int(Option::IterationLimit, limit);
        const Result result = solve(model);
        const bool crossed = result.claim != Claim::None && result.objective < -gap;
        ASSERT_EQ(gains.size() - warned, crossed ? 1U : 0U);
        if (crossed)
        {
            EXPECT_NEAR(gains.back(), -result.objective, gap);
            EXPECT_EQ(allowed, gap);
        }
        warned = gains.size();
    }
    EXPECT_GT(warned, 0U);
}

TEST_F(CrossingTest, Pinned)
{
    env.options().set_bool(Option::Presolve, true);
    for (const Real price : {kPrice, -kPrice})
    {
        const Result result = solve(pinned(price));
        EXPECT_GE(result.claim, Claim::Local);
    }
    EXPECT_EQ(gains.size(), 1U);
}

TEST_F(CrossingTest, Bounded)
{
    const Tolerances tolerances(Lookup(env.options()));
    env.options().set_bool(Option::Presolve, true);
    for (const Model &model : {fixed(), chained()})
    {
        for (const int preset : kPresets)
        {
            SCOPED_TRACE(preset);
            env.options().set_int(Option::Stopping, preset);
            const Result result = solve(model);
            EXPECT_GE(result.claim, Claim::Local);
            EXPECT_GE(result.objective, result.bound - threshold_of(1.0, tolerances.gap()));
        }
    }
    EXPECT_TRUE(gains.empty());
}

TEST_F(CrossingTest, Vacant)
{
    for (const int preset : kPresets)
    {
        SCOPED_TRACE(preset);
        env.options().set_int(Option::Stopping, preset);
        const Result result = solve(vacant());
        EXPECT_GE(result.claim, Claim::Local);
        EXPECT_EQ(check_of(result.report, kFeasibility).verdict, Verdict::Passed);
        EXPECT_NEAR(result.objective, 0.0, kPrice * kApart);
    }
    EXPECT_EQ(gains.size(), kPresets.size());
}

TEST_F(CrossingTest, Distant)
{
    const Result result = solve(distant());
    EXPECT_EQ(result.termination, TerminationStatus::LocallyInfeasible);
    EXPECT_EQ(result.claim, Claim::Local);
}
