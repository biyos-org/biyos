#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "failure.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/start/lsq.hpp"
#include "ipm/start/push.hpp"
#include "ipm/step/boundary.hpp"
#include "linalg/factor/factor.hpp"
#include "quadratic.hpp"
#include "solver/bricks.hpp"
#include "spans.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::ipm::Blocks;
using biyos::ipm::Boundary;
using biyos::ipm::Correction;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Kkt;
using biyos::ipm::LeastSquares;
using biyos::ipm::Push;
using biyos::ipm::Values;
using biyos::linalg::LinearSolver;
using biyos::test::Bound;
using biyos::test::child;
using biyos::test::failure;
using biyos::test::Quadratic;
using biyos::test::Row;
using biyos::test::Spans;
using biyos::test::spans;
using biyos::test::top;

using Reals = std::vector<Real>;
using Indices = std::vector<Index>;

constexpr Real kAccuracy = 1e-12;
constexpr Real kMu = 0.1;

constexpr Bound kFree{.lower = -kInfinity, .upper = kInfinity};

Quadratic boxed()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 4.0},
                                       {.lower = 2.0, .upper = 2.0},
                                       {.lower = -kInfinity, .upper = 3.0},
                                       {.lower = 100.0, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = kInfinity},
                                       {.lower = 0.0, .upper = 0.5}};
    const Reals none(6, 0.0);
    const std::vector<Row> rows{
        {.function = {.linear = {1.0, 0.0, 0.0, 0.0, 0.0, 0.0}, .quadratic = {}},
         .bound = {.lower = 1.0, .upper = 1.0}},
        {.function = {.linear = {0.0, 0.0, 1.0, 0.0, 0.0, 0.0}, .quadratic = {}},
         .bound = {.lower = -kInfinity, .upper = -5.0}},
        {.function = {.linear = {0.0, 0.0, 0.0, 0.0, 1.0, 0.0}, .quadratic = {}},
         .bound = {.lower = 0.0, .upper = 10.0}}};
    return {{.linear = none, .quadratic = {}}, variables, rows};
}

Row equal(const Reals &linear, Real value)
{
    return {.function = {.linear = linear, .quadratic = {}},
            .bound = {.lower = value, .upper = value}};
}

Row above(const Reals &linear, Real value)
{
    return {.function = {.linear = linear, .quadratic = {}},
            .bound = {.lower = value, .upper = kInfinity}};
}

Quadratic optimal()
{
    const Reals identity{1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0};
    const std::vector<Row> rows{equal({1.0, 1.0, 0.0}, 3.0), equal({0.0, 1.0, 1.0}, 5.0)};
    const std::vector<Bound> variables(3, kFree);
    return {{.linear = {1.0, -1.0, -4.0}, .quadratic = identity}, variables, rows};
}

Quadratic linear(const Reals &objective, const std::vector<Row> &rows)
{
    const std::vector<Bound> variables(objective.size(), kFree);
    return {{.linear = objective, .quadratic = {}}, variables, rows};
}

Quadratic bounded()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{equal({1.0, 1.0}, 2.0)};
    return {{.linear = {0.0, 0.0}, .quadratic = {1.0, 0.0, 0.0, 1.0}}, variables, rows};
}

Real margin(Real bound, Real width)
{
    return (std::min)(Push::kMagnitude * (std::max)(1.0, std::abs(bound)), Push::kWidth * width);
}

class StartTest : public testing::Test
{
  protected:
    void SetUp() override { biyos::solver::add_bricks(env.registry(), env.pool()); }

    Reals estimates(Quadratic &model, const std::vector<Reals> &starts, Timing timed)
    {
        const Lookup lookup(options);
        Form built = Form::build(model, lookup, timed);
        const Blocks parts(built);
        Iterate point(built.counts(), parts.size());
        Values evaluated = built.values();
        const auto solver = env.registry().select<LinearSolver>(lookup);
        const auto kkt = env.registry().select<Kkt>(lookup);
        const auto correction = env.registry().select<Correction>(lookup);
        correction->prepare(solver->capabilities(), kkt->definite());
        kkt->prepare(built, parts, *solver, timed);
        LeastSquares lsq;
        lsq.prepare(built, parts, *kkt, *correction);
        for (const Reals &start : starts)
        {
            lsq.point(built, start, point, timed);
            built.evaluate(point.x, evaluated, timed);
            lsq.complete(built, parts, evaluated, kMu, point, timed);
        }
        return point.lambda;
    }

    Reals estimate(Quadratic &model, const Reals &start, Timing timed)
    {
        return estimates(model, {start}, timed);
    }

    Reals estimate(Quadratic &model, const Reals &start) { return estimate(model, start, timing); }

    void exact()
    {
        options.set_double(Option::FeasAbs, 0.0);
        options.set_double(Option::FeasRel, 0.0);
    }

    Real lower(int i) const { return form.relaxed().x.lower[static_cast<std::size_t>(i)]; }
    Real upper(int i) const { return form.relaxed().x.upper[static_cast<std::size_t>(i)]; }

    Env env;
    Options options{env};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Quadratic problem = boxed();
    Form form = Form::build(problem, Lookup(options), timing);
    Blocks blocks{form};
    Iterate iterate{form.counts(), blocks.size()};
    Values values = form.values();
    Push push;
};

}

TEST_F(StartTest, Constants)
{
    EXPECT_EQ(Push::kMagnitude, 1e-2);
    EXPECT_EQ(Push::kWidth, 1e-2);
    EXPECT_EQ(LeastSquares::kLargest, 1e3);
}

TEST_F(StartTest, Point)
{
    ASSERT_EQ(iterate.x.size(), 5U);
    push.point(form, Reals{-1.0, 7.0, 3.0, 50.0, -8.0, 0.25}, iterate, timing);
    const Real width = upper(0) - lower(0);
    EXPECT_EQ(iterate.x[0], lower(0) + margin(lower(0), width));
    EXPECT_EQ(iterate.x[1], upper(1) - margin(upper(1), kInfinity));
    EXPECT_EQ(iterate.x[2], lower(2) + margin(lower(2), kInfinity));
    EXPECT_EQ(iterate.x[3], -8.0);
    EXPECT_EQ(iterate.x[4], 0.25);
}

TEST_F(StartTest, Narrow)
{
    push.point(form, Reals{0.0, 0.0, 0.0, 0.0, 0.0, 1.0}, iterate, timing);
    const Real width = upper(4) - lower(4);
    EXPECT_EQ(iterate.x[4], upper(4) - Push::kWidth * width);
    EXPECT_LT(Push::kWidth * width, Push::kMagnitude);
}

TEST_F(StartTest, Inside)
{
    push.point(form, Reals{2.0, 0.0, -1.0, 200.0, 1.0, 0.25}, iterate, timing);
    EXPECT_EQ(iterate.x, (Reals{2.0, -1.0, 200.0, 1.0, 0.25}));
}

TEST_F(StartTest, Complete)
{
    ASSERT_EQ(iterate.s.size(), 2U);
    values.rows = {0.5, 7.0, 4.0};
    iterate.lambda.assign(iterate.lambda.size(), 3.0);
    iterate.w.assign(iterate.w.size(), 3.0);
    EXPECT_EQ(push.complete(form, blocks, values, kMu, iterate, timing), Indices{});
    const Real upper = form.relaxed().s.upper[0];
    EXPECT_EQ(iterate.s[0], upper - margin(upper, kInfinity));
    EXPECT_EQ(iterate.s[1], 4.0);
    EXPECT_EQ(iterate.lambda, Reals(3, 0.0));
    EXPECT_EQ(iterate.w, Reals(iterate.w.size(), 1.0));
}

TEST_F(StartTest, Multipliers)
{
    problem.set_multipliers({1.5, -2.5, 4.0});
    const Form given = Form::build(problem, Lookup(options), timing);
    values.rows = {1.0, -6.0, 4.0};
    iterate.lambda.assign(iterate.lambda.size(), 3.0);
    push.complete(given, Blocks{given}, values, kMu, iterate, timing);
    EXPECT_EQ(iterate.lambda, (Reals{1.5, -2.5, 4.0}));
}

TEST_F(StartTest, BoundMultipliers)
{
    problem.set_multipliers({}, {2.0, 7.0, -3.0, 0.0, 5.0, -0.5});
    const Form given = Form::build(problem, Lookup(options), timing);
    push.point(given, Reals(6, 0.0), iterate, timing);
    values.rows = {1.0, -6.0, 4.0};
    const Indices taken = push.complete(given, Blocks{given}, values, kMu, iterate, timing);
    EXPECT_EQ(taken, (Indices{0, 4, 5}));
    const Real wide = kMu / (upper(0) - lower(0));
    const Real narrow = kMu / (upper(4) - lower(4));
    EXPECT_EQ(iterate.w, (Reals{2.0 + wide, 1.0, 1.0, 1.0, 3.0, 0.5 + narrow, 1.0, 1.0, 1.0}));
}

TEST_F(StartTest, Thin)
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 1e-6}, {.lower = 0.0, .upper = 4.0}};
    const std::vector<Row> rows{{.function = {.linear = {0.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 0.0, .upper = 1e-4}},
                                {.function = {.linear = {0.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 0.0, .upper = 4.0}}};
    Quadratic narrow{{.linear = {0.0, 0.0}, .quadratic = {}}, variables, rows};
    narrow.set_multipliers({}, {3.0, 0.0});
    const Form thin = Form::build(narrow, Lookup(options), timing);
    const Blocks sides{thin};
    Iterate first{thin.counts(), sides.size()};
    push.point(thin, Reals(2, 0.0), first, timing);
    push.complete(thin, sides, thin.values(), kMu, first, timing);
    const Real side = kMu / (thin.relaxed().x.upper[0] - thin.relaxed().x.lower[0]);
    const Real row = kMu / (thin.relaxed().s.upper[0] - thin.relaxed().s.lower[0]);
    EXPECT_EQ(first.w, (Reals{3.0 + side, 1.0, side, 1.0, row, 1.0, row, 1.0}));
}

TEST_F(StartTest, Floored)
{
    problem.set_multipliers({}, {2.0, 0.0, 0.0, 0.0, 0.0, 1e12});
    const Form given = Form::build(problem, Lookup(options), timing);
    const Blocks sides{given};
    Boundary step;
    step.prepare(sides);
    push.point(given, Reals(6, 0.0), iterate, timing);
    iterate.x[0] = lower(0) + 1e-13;
    iterate.x[2] = 1e12;
    const Indices taken = push.complete(given, sides, values, kMu, iterate, timing);
    step.reset(iterate, taken, kMu, timing);
    const Real near = iterate.x[0] - lower(0);
    EXPECT_EQ(iterate.w[0], kMu / (Boundary::kDeviation * near));
    EXPECT_GT(iterate.w[0], 2.0);
    EXPECT_EQ(iterate.w[1], 1.0);
    EXPECT_EQ(iterate.w[2], Boundary::kDeviation * kMu / (iterate.x[4] - lower(4)));
    EXPECT_LT(iterate.w[2], 1e12);
}

TEST_F(StartTest, Timing)
{
    TimingTree timings;
    const Timing timed{env.stream(), timings};
    push.point(form, Reals(6, 0.0), iterate, timed);
    push.complete(form, blocks, values, kMu, iterate, timed);
    Boundary step;
    step.prepare(blocks);
    step.reset(iterate, Indices{}, kMu, timed);
    EXPECT_EQ(spans(timings, TimingTree::kNone), (Spans{{"start", 2}}));
}

TEST_F(StartTest, Optimal)
{
    Quadratic model = optimal();
    const Reals lambda = estimate(model, {1.0, 2.0, 3.0});
    ASSERT_EQ(lambda.size(), 2U);
    EXPECT_NEAR(lambda[0], 2.0, kAccuracy);
    EXPECT_NEAR(lambda[1], -1.0, kAccuracy);
}

TEST_F(StartTest, Given)
{
    for (const Reals &given : {Reals{0.0, 0.0}, Reals{7.0, 3.0}, Reals{2.0, -1.0}})
    {
        SCOPED_TRACE(given.front());
        Quadratic model = optimal();
        model.set_multipliers(given);
        const Reals lambda = estimate(model, {1.0, 2.0, 3.0});
        ASSERT_EQ(lambda.size(), 2U);
        EXPECT_NEAR(lambda[0], 2.0, kAccuracy);
        EXPECT_NEAR(lambda[1], -1.0, kAccuracy);
    }
}

TEST_F(StartTest, Dropped)
{
    const std::vector<Row> rows{equal({1.0, 1.0}, 1.0), equal({1.0, 1.0}, 1.0)};
    Quadratic model = linear({1.0, 1.0}, rows);
    model.set_multipliers({7.0, 3.0});
    EXPECT_EQ(estimate(model, {0.5, 0.5}), Reals(2, 0.0));
}

TEST_F(StartTest, Infeasible)
{
    Quadratic model = optimal();
    const Reals lambda = estimate(model, {2.0, 2.0, 3.0});
    EXPECT_NEAR(lambda[0], 8.0 / 3.0, kAccuracy);
    EXPECT_NEAR(lambda[1], -4.0 / 3.0, kAccuracy);
}

TEST_F(StartTest, Bounded)
{
    Quadratic model = bounded();
    const Reals lambda = estimate(model, {1.0, 1.0});
    EXPECT_NEAR(lambda[0], 0.5, kAccuracy);
}

TEST_F(StartTest, ExactBound)
{
    exact();
    Quadratic model = bounded();
    const Reals lambda = estimate(model, {1.0, 1.0});
    EXPECT_NEAR(lambda[0], 0.5, kAccuracy);
}

TEST_F(StartTest, ExactRow)
{
    exact();
    Quadratic model = linear({1.0, 0.0}, {above({1.0, 0.0}, 0.0)});
    EXPECT_NEAR(estimate(model, {1.0, 0.0})[0], 1.0, kAccuracy);
}

TEST_F(StartTest, Overflow)
{
    Quadratic model = optimal();
    const Reals huge(3, (std::numeric_limits<Real>::max)());
    EXPECT_EQ(estimates(model, {{1.0, 2.0, 3.0}, huge}, timing), Reals(2, 0.0));
}

TEST_F(StartTest, Largest)
{
    Quadratic model = linear({LeastSquares::kLargest}, {equal({1.0}, 1.0)});
    EXPECT_EQ(estimate(model, {1.0}), Reals{LeastSquares::kLargest});
}

TEST_F(StartTest, Large)
{
    Quadratic model = linear({2.0 * LeastSquares::kLargest}, {equal({1.0}, 1.0)});
    EXPECT_EQ(estimate(model, {1.0}), Reals{0.0});
}

TEST_F(StartTest, Illposed)
{
    const std::vector<Row> rows{equal({1.0, 1.0}, 1.0), equal({1.0, 1.0 + 1e-6}, 1.0)};
    Quadratic model = linear({1.0, 0.0}, rows);
    EXPECT_EQ(estimate(model, {0.5, 0.5}), Reals(2, 0.0));
}

TEST_F(StartTest, Dependent)
{
    const std::vector<Row> rows{equal({1.0, 1.0}, 1.0), equal({1.0, 1.0}, 1.0)};
    Quadratic model = linear({1.0, 1.0}, rows);
    EXPECT_EQ(estimate(model, {0.5, 0.5}), Reals(2, 0.0));
}

TEST_F(StartTest, Timed)
{
    TimingTree timings;
    Quadratic model = optimal();
    estimate(model, {1.0, 2.0, 3.0}, {env.stream(), timings});
    const std::size_t start = top(timings, "start");
    EXPECT_NE(child(timings, start, "multipliers"), TimingTree::kNone);
}

TEST_F(StartTest, Unconstrained)
{
    TimingTree timings;
    const std::vector<Row> none;
    Quadratic model = linear({1.0}, none);
    EXPECT_TRUE(estimate(model, {1.0}, {env.stream(), timings}).empty());
    EXPECT_EQ(spans(timings, top(timings, "start")), Spans{});
}

TEST_F(StartTest, Unprepared)
{
    LeastSquares lsq;
    lsq.point(form, Reals(6, 0.0), iterate, timing);
    EXPECT_EQ(failure([&] { lsq.complete(form, blocks, values, kMu, iterate, timing); }),
              "internal error: start: complete before prepare");
}
