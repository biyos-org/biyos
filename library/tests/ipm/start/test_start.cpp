#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/start/push.hpp"
#include "ipm/step/boundary.hpp"
#include "quadratic.hpp"
#include "spans.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::ipm::Blocks;
using biyos::ipm::Boundary;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Push;
using biyos::test::Bound;
using biyos::test::Quadratic;
using biyos::test::Row;
using biyos::test::Spans;
using biyos::test::spans;

using Reals = std::vector<Real>;
using Indices = std::vector<Index>;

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

Real margin(Real bound, Real width)
{
    return (std::min)(Push::kMagnitude * (std::max)(1.0, std::abs(bound)), Push::kWidth * width);
}

class StartTest : public testing::Test
{
  protected:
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
    biyos::ipm::Values values = form.values();
    Push push;
};

}

TEST_F(StartTest, Constants)
{
    EXPECT_EQ(Push::kMagnitude, 1e-2);
    EXPECT_EQ(Push::kWidth, 1e-2);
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
    EXPECT_EQ(push.complete(form, blocks, values, iterate, timing), Indices{});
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
    push.complete(given, Blocks{given}, values, iterate, timing);
    EXPECT_EQ(iterate.lambda, (Reals{1.5, -2.5, 4.0}));
}

TEST_F(StartTest, BoundMultipliers)
{
    problem.set_multipliers({}, {2.0, 7.0, -3.0, 0.0, 5.0, -0.5});
    const Form given = Form::build(problem, Lookup(options), timing);
    push.point(given, Reals(6, 0.0), iterate, timing);
    values.rows = {1.0, -6.0, 4.0};
    const Indices taken = push.complete(given, Blocks{given}, values, iterate, timing);
    EXPECT_EQ(taken, (Indices{0, 4, 5}));
    EXPECT_EQ(iterate.w, (Reals{2.0, 1.0, 1.0, 1.0, 3.0, 0.5, 1.0, 1.0, 1.0}));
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
    const Indices taken = push.complete(given, sides, values, iterate, timing);
    const Real mu = 0.1;
    step.reset(iterate, taken, mu, timing);
    const Real near = iterate.x[0] - lower(0);
    EXPECT_EQ(iterate.w[0], mu / (Boundary::kDeviation * near));
    EXPECT_GT(iterate.w[0], 2.0);
    EXPECT_EQ(iterate.w[1], 1.0);
    EXPECT_EQ(iterate.w[2], Boundary::kDeviation * mu / (iterate.x[4] - lower(4)));
    EXPECT_LT(iterate.w[2], 1e12);
}

TEST_F(StartTest, Timing)
{
    TimingTree calls;
    const Timing timed{env.stream(), calls};
    push.point(form, Reals(6, 0.0), iterate, timed);
    push.complete(form, blocks, values, iterate, timed);
    Boundary step;
    step.prepare(blocks);
    step.reset(iterate, Indices{}, 0.1, timed);
    EXPECT_EQ(spans(calls, TimingTree::kNone), (Spans{{"start", 2}}));
}
