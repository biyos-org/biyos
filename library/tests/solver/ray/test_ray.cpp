#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"
#include "equilibrium.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "pinned.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

namespace
{

using biyos::Claim;
using biyos::Env;
using biyos::kInfinity;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Option;
using biyos::Real;
using biyos::ResultStatus;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::solver::Result;
using biyos::test::continuous;
using biyos::test::Equilibrium;
using biyos::test::model_of;
using biyos::test::weighted;

constexpr Real kNear = 1e-5;

void expect_open(const Result &result)
{
    EXPECT_FALSE(result.termination == TerminationStatus::Infeasible &&
                 result.claim == Claim::Global);
}

void expect_proved(const Result &result)
{
    EXPECT_EQ(result.termination, TerminationStatus::Infeasible);
    EXPECT_EQ(result.claim, Claim::Global);
}

Equilibrium balanced(Real coefficient)
{
    return {
        .variables = {continuous(-kInfinity, 20.0), continuous(-kInfinity, 20.0)},
        .objective = weighted({1.0, 1.0}),
        .rows = {{.function = weighted({1.0, 1.0}), .lower = 10.0, .upper = 10.0},
                 {.function = weighted({1.0, -1.0}), .lower = 0.0, .upper = 0.0},
                 {.function = weighted({coefficient, coefficient}), .lower = 0.0}},
    };
}

Equilibrium fixed(Real coefficient)
{
    return {
        .variables = {continuous(-kInfinity, 20.0)},
        .objective = weighted({1.0}),
        .rows = {{.function = weighted({coefficient}), .lower = 0.0},
                 {.function = weighted({1.0}), .lower = 10.0, .upper = 10.0}},
    };
}

Equilibrium steep()
{
    return {
        .variables = {continuous(-2.0, kInfinity), continuous(-10.0, kInfinity)},
        .objective = weighted({1.0, 1.0}),
        .sense = ObjectiveSense::Maximize,
        .rows = {{.function = weighted({1e7, 0.0}), .lower = -2e7, .upper = -2e7},
                 {.function = weighted({4e5, 2.0}), .lower = -800020.0, .upper = -800020.0},
                 {.function = weighted({0.0, 1e150}), .lower = -1e151}},
    };
}

Equilibrium within()
{
    return {
        .variables = {continuous(-kInfinity, 4.0)},
        .rows = {{.function = weighted({1e7}), .lower = 40000039.2, .upper = 40000039.2}},
    };
}

Equilibrium missed()
{
    return {
        .variables = {continuous(3.0, 10.0), continuous(0.0, 1.0)},
        .objective = weighted({1.0, -1000.0}),
        .sense = ObjectiveSense::Maximize,
        .rows = {{.function = weighted({1e-3, 1e-3}), .lower = -kInfinity, .upper = 0.0029995}},
    };
}

Equilibrium parallel(Real lower)
{
    return {
        .variables = {continuous(0.0, 1.0), continuous(0.0, 1.0)},
        .rows = {{.function = weighted({1.0, 1.0}), .lower = -kInfinity, .upper = 1.0},
                 {.function = weighted({2.0, 2.0}), .lower = lower}},
    };
}

Equilibrium distant()
{
    return {
        .variables = {continuous(-8.0, kInfinity), continuous(-kInfinity, kInfinity)},
        .objective = weighted({-1.0, -1.0}),
        .rows = {{.function = weighted({1e-150, 0.0}), .lower = 2e-4, .upper = 2e-4},
                 {.function = weighted({-4e-6, -8e-6}), .lower = 0.0},
                 {.function = weighted({0.0, -5e5}), .lower = -1e6}},
    };
}

class RayTest : public testing::TestWithParam<bool>
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.options().set_bool(Option::Presolve, GetParam());
        env.options().set_bool(Option::PropTighten, false);
    }

    Result solve(const Model &model)
    {
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session);
    }

    Env env;
};

}

TEST_P(RayTest, Balanced)
{
    for (const Real coefficient : {1e8, 1e11, 1e12, 1e14})
    {
        const Result result = solve(model_of(balanced(coefficient)));
        EXPECT_EQ(result.termination, TerminationStatus::Optimal) << coefficient;
        EXPECT_NEAR(result.objective, 10.0, kNear) << coefficient;
    }
}

TEST_P(RayTest, Fixed)
{
    for (const Real coefficient : {1e8, 1e12, 1e16, 1e308})
    {
        const Result result = solve(model_of(fixed(coefficient)));
        EXPECT_NE(result.termination, TerminationStatus::Infeasible) << coefficient;
    }
}

TEST_P(RayTest, Steep)
{
    EXPECT_NE(solve(model_of(steep())).termination, TerminationStatus::Infeasible);
}

TEST_P(RayTest, Within)
{
    env.options().set_int(Option::Stopping, BIYOS_STOP_KKT);
    const Result result = solve(model_of(within()));
    EXPECT_EQ(result.primal, ResultStatus::Feasible);
}

TEST_P(RayTest, Missed)
{
    env.options().set_int(Option::Stopping, BIYOS_STOP_KKT);
    EXPECT_NE(solve(model_of(missed())).termination, TerminationStatus::Infeasible);
}

TEST_P(RayTest, Parallel)
{
    const Model model = model_of(parallel(2.000003));
    env.options().set_int(Option::Stopping, BIYOS_STOP_KKT);
    EXPECT_NE(solve(model).termination, TerminationStatus::Infeasible);
    env.options().set_int(Option::Stopping, BIYOS_STOP_GAP);
    expect_proved(solve(model));
}

TEST_P(RayTest, Distant)
{
    expect_open(solve(model_of(distant())));
}

TEST_P(RayTest, Proved)
{
    for (const int preset : {BIYOS_STOP_KKT, BIYOS_STOP_GAP})
    {
        SCOPED_TRACE(preset);
        env.options().set_int(Option::Stopping, preset);
        for (const ObjectiveSense sense : {ObjectiveSense::Minimize, ObjectiveSense::Maximize})
        {
            Equilibrium problem = parallel(3.0);
            problem.sense = sense;
            expect_proved(solve(model_of(problem)));
        }
    }
}

INSTANTIATE_TEST_SUITE_P(Presolve, RayTest, testing::Bool());
