#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/clock.hpp"
#include "equilibrium.hpp"
#include "exact.hpp"
#include "far.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::FakeClock;
using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::Option;
using biyos::Real;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::to_index;
using biyos::Variable;
using biyos::VariableKind;
using biyos::solver::Result;
using biyos::stopping::check_of;
using biyos::stopping::kIterations;
using biyos::test::add_logarithm;
using biyos::test::add_power;
using biyos::test::add_root;
using biyos::test::add_wells;
using biyos::test::continuous;
using biyos::test::exact_sum;
using biyos::test::Scene;
using biyos::test::Steep;
using biyos::test::Term;

using Reals = std::vector<Real>;

constexpr Real kSide = 12.0;
constexpr Real kOptimum = 7.0;
constexpr Real kNear = 1e-5;
constexpr Real kAllowance = 1e-8 * kSide;
constexpr Real kFar = 1e9;
constexpr std::array kDistances{1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15};
constexpr Real kPrice = 1e5;
constexpr std::string_view kMoved =
    "the bounds the point crosses move back within the gap tolerance";
constexpr std::string_view kReturned = "the solve finds no answer and meets points too large to "
                                       "judge, so it starts again from the origin";

Scene level(const Variable &first, Real size, Real price = 1.0)
{
    Scene scene;
    const Index x = scene.add(first, 0.1 * size);
    const Index y = scene.free(-0.37 * size);
    const Index z = scene.free(0.81 * size);
    scene.earn(x, 2.0 * price);
    scene.earn(y, -3.0 * price);
    scene.earn(z, -4.0 * price);
    scene.limit({.function = {.linear = {{.variable = x, .coefficient = 1.0},
                                         {.variable = y, .coefficient = -3.0},
                                         {.variable = z, .coefficient = -4.0}}},
                 .lower = kSide,
                 .upper = kSide});
    return scene;
}

Scene level(Real size)
{
    return level(continuous(-5.0, kInfinity), size);
}

Scene steep(Real size, Real price = kPrice)
{
    Scene scene = level(continuous(-5.0, kInfinity), size, price);
    scene.earn(scene.add(continuous(1.0, 1.0), 1.0), -kOptimum * price);
    return scene;
}

Scene unreachable(Real start)
{
    Scene scene;
    const Index a = scene.add(continuous(1e15, 3e15), start);
    const Index b = scene.free(0.0);
    scene.earn(a, 1.0);
    scene.limit({.function = {.linear = {{.variable = a, .coefficient = 1.0},
                                         {.variable = b, .coefficient = -0.1}}},
                 .lower = 0.3,
                 .upper = 0.3});
    return scene;
}

Real miss_of(const Reals &x)
{
    const std::array terms{Term{.left = 1.0, .right = x[0]},
                           Term{.left = -3.0, .right = x[1]},
                           Term{.left = -4.0, .right = x[2]},
                           Term{.left = -1.0, .right = kSide}};
    return std::abs(exact_sum(terms).value());
}

void expect_solved(const Result &result, Real optimum)
{
    EXPECT_NE(result.claim, Claim::None);
    EXPECT_NEAR(result.objective, optimum, kNear);
}

void expect_level(const Result &result, Real optimum)
{
    expect_solved(result, optimum);
    EXPECT_LE(miss_of(result.point.x), kAllowance);
}

class FarTest : public testing::Test
{
  protected:
    FarTest() : FarTest(std::make_unique<FakeClock>()) {}

    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        const auto listen = [this](const Event &event) { hear(event); };
        const auto count = [this](const Event &event) { follow(event); };
        env.events().add_hook(EventKind::Message, EventLevel::Info, listen);
        env.events().add_hook(EventKind::Iteration, EventLevel::Info, count);
    }

    void hear(const Event &event)
    {
        heard.push_back(event.text);
        if (event.text != kReturned)
        {
            return;
        }
        ++returns;
        former = iterations.back();
        expire(late);
        if (interrupted)
        {
            env.interrupt().request();
        }
    }

    void follow(const Event &event)
    {
        iterations.push_back(std::stoi(event.fields[0].value));
        expire(iterations.back() == expiry);
    }

    void expire(bool due)
    {
        if (due)
        {
            clock.advance_wall(std::chrono::hours(1));
        }
    }

    Result solve(const Model &model, const Reals &start)
    {
        returns = 0;
        iterations.clear();
        heard.clear();
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session, start);
    }

    Result solve(const Scene &scene) { return solve(scene.model(), scene.start()); }

    Scene returning()
    {
        for (const Real distance : kDistances)
        {
            const Scene scene = steep(distance);
            solve(scene);
            if (returns == 1)
            {
                return scene;
            }
        }
        throw std::logic_error("no start needs a second run");
    }

    FakeClock &clock;
    Env env;
    std::vector<int> iterations;
    std::vector<std::string> heard;
    std::ptrdiff_t returns = 0;
    int former = 0;
    int expiry = -1;
    bool late = false;
    bool interrupted = false;

  private:
    explicit FarTest(std::unique_ptr<FakeClock> fake) : clock(*fake), env(std::move(fake)) {}
};

}

TEST_F(FarTest, Rows)
{
    std::ptrdiff_t total = 0;
    for (const Real distance : kDistances)
    {
        SCOPED_TRACE(distance);
        expect_level(solve(level(distance)), kOptimum);
        EXPECT_LE(returns, 1);
        total += returns;
    }
    EXPECT_GT(total, 0);
}

TEST_F(FarTest, Crossed)
{
    expect_level(solve(returning()), 0.0);
    const auto returned = std::ranges::find(heard, kReturned);
    ASSERT_NE(returned, heard.end());
    EXPECT_EQ(std::count(heard.begin(), returned, kMoved), 0);
    EXPECT_EQ(std::count(returned, heard.end(), kMoved), 1);
}

TEST_F(FarTest, Excused)
{
    const Scene scene = returning();
    const Reals origin(scene.start().size());
    solve(scene);
    const int whole = iterations.back();
    const int first = former + 1;
    for (int limit = first + 1; limit <= whole; ++limit)
    {
        SCOPED_TRACE(limit);
        env.options().set_int(Option::IterationLimit, limit);
        const Result far = solve(scene);
        EXPECT_EQ(returns, 1);
        env.options().set_int(Option::IterationLimit, limit - first);
        EXPECT_EQ(far.claim, solve(scene.model(), origin).claim);
    }
}

TEST_F(FarTest, Fresh)
{
    std::ptrdiff_t total = 0;
    for (const Real distance : kDistances)
    {
        SCOPED_TRACE(distance);
        const Scene scene = steep(distance, 1e2);
        const Result far = solve(scene);
        total += returns;
        if (returns == 1)
        {
            EXPECT_EQ(far.point.x, solve(scene.model(), Reals(scene.start().size())).point.x);
        }
    }
    EXPECT_GT(total, 0);
}

TEST_F(FarTest, Outside)
{
    Scene scene = level(1.0);
    const Index t = scene.free(2.0);
    Model model = scene.model();
    add_root(model, 0, t);
    const Result result = solve(model, scene.start());
    EXPECT_EQ(result.termination, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(returns, 0);
}

TEST_F(FarTest, Nodes)
{
    const Variable whole{.kind = VariableKind::Integer, .lower = -5.0, .upper = 9.0};
    for (const Real distance : kDistances)
    {
        SCOPED_TRACE(distance);
        solve(level(whole, distance));
        EXPECT_EQ(returns, 0);
    }
}

TEST_F(FarTest, Split)
{
    constexpr Real kSize = 1e13;
    Scene scene;
    const Index x = scene.add({.kind = VariableKind::Integer, .lower = -1.5, .upper = 9.0}, 3.0);
    const Index y = scene.free(0.6112693445757031 * kSize);
    const Index z = scene.free(0.2903132345527411 * kSize);
    const Index w = scene.free(2.8473998083733023);
    const Index k = scene.add({.kind = VariableKind::Integer, .lower = 0.0, .upper = 9.0}, 1.0);
    scene.earn(x, 2.0);
    scene.earn(y, -8.0);
    scene.earn(z, -4.0);
    scene.earn(k, 1.0);
    scene.limit({.function = {.linear = {{.variable = x, .coefficient = 1.0},
                                         {.variable = y, .coefficient = -8.0},
                                         {.variable = z, .coefficient = -4.0}}},
                 .lower = 20.0,
                 .upper = 20.0});
    scene.limit({.function = {.linear = {{.variable = k, .coefficient = 2.0}}}, .lower = 3.0});
    scene.limit({.lower = -kInfinity, .upper = -1.0});
    Model model = scene.model();
    add_wells(model, model.constraint(2).function, w);
    expect_solved(solve(model, scene.start()), 21.0);
    EXPECT_EQ(returns, 0);
}

TEST_F(FarTest, Multipliers)
{
    for (const Real distance : kDistances)
    {
        SCOPED_TRACE(distance);
        const Scene scene = level(distance);
        Model model = scene.model();
        const std::array<Index, 1> first{0};
        const std::array multiplier{distance};
        model.set_multiplier_starts(Family::Constraint, first, multiplier);
        model.set_multiplier_starts(Family::Variable, first, multiplier);
        expect_level(solve(model, scene.start()), kOptimum);
    }
}

TEST_F(FarTest, Slack)
{
    for (const auto beside : {&Scene::apart, &Scene::balance})
    {
        Scene scene((Steep()));
        const Index w = scene.free(3.2);
        (scene.*beside)(kFar);
        Model model = scene.model();
        add_wells(model, 0, w);
        expect_solved(solve(model, scene.start()), 997.75);
        EXPECT_EQ(returns, 0);
    }
}

TEST_F(FarTest, Cave)
{
    for (const auto beside : {&Scene::apart, &Scene::balance})
    {
        Scene scene({.slope = 2e3, .fixed = 20});
        const Index w = scene.free(3.2);
        scene.limit({.lower = -kInfinity, .upper = -1.0});
        (scene.*beside)(kFar);
        Model model = scene.model();
        add_wells(model, model.constraint(1).function, w);
        expect_solved(solve(model, scene.start()), 2e3);
        EXPECT_EQ(returns, 0);
    }
}

TEST_F(FarTest, Logarithm)
{
    Scene scene((Steep()));
    const Index t = scene.free(2.0);
    scene.apart(kFar);
    Model model = scene.model();
    add_logarithm(model, 0, t);
    expect_solved(solve(model, scene.start()), 1001.0);
    EXPECT_EQ(returns, 0);
}

TEST_F(FarTest, Undefined)
{
    std::ptrdiff_t unsolved = 0;
    for (const Real distance : kDistances)
    {
        SCOPED_TRACE(distance);
        Scene scene = level(distance);
        const Index t = scene.free(2.0);
        Model model = scene.model();
        add_logarithm(model, 0, t);
        unsolved += solve(model, scene.start()).claim == Claim::None ? 1 : 0;
        EXPECT_EQ(returns, 0);
    }
    EXPECT_GT(unsolved, 0);
}

TEST_F(FarTest, Callback)
{
    for (const auto &[exponent, smooth] :
         {std::pair(2.0, true), {1.5, false}, {0.5, false}, {-1.0, false}})
    {
        SCOPED_TRACE(exponent);
        std::ptrdiff_t total = 0;
        std::ptrdiff_t unsolved = 0;
        for (const Real distance : kDistances)
        {
            Scene scene = level(distance);
            const Index t = scene.free(2.0);
            Model model = scene.model();
            add_power(model, t, exponent);
            unsolved += solve(model, scene.start()).claim == Claim::None ? 1 : 0;
            total += returns;
        }
        EXPECT_EQ(total > 0, smooth);
        EXPECT_EQ(unsolved == 0, smooth);
    }
}

TEST_F(FarTest, Origin)
{
    Scene paired = unreachable(0.0);
    const Index u = paired.free(0.0);
    paired.relate({.function = {.constant = 5.0, .linear = {{.variable = u, .coefficient = 2.0}}},
                   .multiplier = {.linear = {{.variable = u, .coefficient = 1.0}}}});
    for (const Scene &scene : {unreachable(0.0), paired})
    {
        EXPECT_EQ(solve(scene).claim, Claim::None);
        EXPECT_EQ(returns, 0);
    }
}

TEST_F(FarTest, Once)
{
    const Scene scene = unreachable(2e15);
    const Result result = solve(scene);
    EXPECT_EQ(returns, 1);
    EXPECT_EQ(result.termination, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(result.claim, Claim::None);
    EXPECT_EQ(check_of(result.report, kIterations).value, iterations.back());
    env.options().set_int(Option::IterationLimit, former + 1);
    const Result first = solve(scene);
    EXPECT_EQ(returns, 1);
    EXPECT_EQ(first.termination, TerminationStatus::IterationLimit);
    EXPECT_EQ(result.point.x, first.point.x);
}

TEST_F(FarTest, Limit)
{
    const Scene scene = level(1e10);
    solve(scene);
    ASSERT_EQ(returns, 1);
    const int whole = iterations.back();
    const int last = former;
    for (int limit = 1; limit < whole; ++limit)
    {
        SCOPED_TRACE(limit);
        env.options().set_int(Option::IterationLimit, limit);
        const Result result = solve(scene);
        EXPECT_EQ(result.termination, TerminationStatus::IterationLimit);
        EXPECT_EQ(result.claim, Claim::None);
        EXPECT_EQ(iterations.back(), limit);
        EXPECT_EQ(check_of(result.report, kIterations).value, limit);
        EXPECT_EQ(returns, limit > last ? 1 : 0);
    }
}

TEST_F(FarTest, Deadline)
{
    env.options().set_double(Option::TimeLimit, 1.0);
    const Scene scene = level(1e10);
    late = true;
    const Result second = solve(scene);
    EXPECT_EQ(returns, 1);
    EXPECT_EQ(second.termination, TerminationStatus::TimeLimit);
    EXPECT_EQ(second.claim, Claim::None);
    EXPECT_LE(iterations.back(), former + 1);
    expiry = former;
    const Result first = solve(scene);
    EXPECT_EQ(returns, 0);
    EXPECT_EQ(first.termination, TerminationStatus::TimeLimit);
    EXPECT_EQ(first.claim, Claim::None);
}

TEST_F(FarTest, Interrupted)
{
    interrupted = true;
    const Result result = solve(level(1e10));
    EXPECT_EQ(returns, 1);
    EXPECT_EQ(result.termination, TerminationStatus::UserStop);
    EXPECT_EQ(result.claim, Claim::None);
}
