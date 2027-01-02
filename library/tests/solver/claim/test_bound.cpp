#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"
#include "equilibrium.hpp"
#include "formula.hpp"
#include "mixed.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "pinned.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Constraint;
using biyos::Env;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::Objective;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::Variable;
using biyos::solver::Result;
using biyos::test::affine;
using biyos::test::continuous;
using biyos::test::Equilibrium;
using biyos::test::formula_model;
using biyos::test::integer;
using biyos::test::model_of;
using biyos::test::Nodes;
using biyos::test::power;
using biyos::test::separable;
using biyos::test::unary;
using biyos::test::variable;
using biyos::test::weighted;

constexpr Index kColumns = 12;
constexpr int kFar = 1000000;
constexpr Real kReach = 3.0;
constexpr Real kStep = 0.125;
constexpr Real kLowest = 2.0 - 2.0 * std::numbers::ln2;

template <int Centre> Offset squares(Model &model, Nodes x)
{
    std::vector<Offset> terms;
    std::vector<Real> weights{0.0};
    for (const Offset column : x)
    {
        const Real shift = kStep * static_cast<Real>(terms.size());
        terms.push_back(power(model, affine(model, shift - Centre, {column}, {1.0}), 2.0));
        weights.push_back(1.0);
    }
    return model.add_node(BIYOS_OP_SUM, terms, weights);
}

Offset coupled(Model &model, Nodes x)
{
    const Offset sum = affine(model, -kFar, {x[0], x[1]}, {1.0, 1.0});
    const Offset gap = affine(model, 0.0, {x[0], x[1]}, {1.0, -1.0});
    return affine(model, 0.0, {power(model, sum, 2.0), power(model, gap, 2.0)}, {1.0, 1.0});
}

Offset valley(Model &model, Nodes x)
{
    return affine(model, 0.0, {unary(model, BIYOS_OP_EXP, x[0]), x[0]}, {1.0, -2.0});
}

Offset hill(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_NEG, valley(model, x));
}

Offset wave(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_SIN, x[0]);
}

Offset exponential(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_EXP, x[0]);
}

std::vector<Variable> around(Real centre, Index columns)
{
    return std::vector<Variable>(biyos::to_size(columns),
                                 continuous(centre - kReach, centre + kReach));
}

Model peak()
{
    Model model = formula_model(around(0.0, 1), {hill});
    Objective highest = biyos::default_objective(0, 0);
    highest.sense = ObjectiveSense::Maximize;
    model.set_objectives(std::array<Index, 1>{0}, std::array{highest});
    return model;
}

Model capped()
{
    return model_of({
        .variables = {continuous(0.0, kInfinity)},
        .objective = weighted({2.0}),
        .sense = ObjectiveSense::Maximize,
        .rows = {{.function = weighted({2.0}), .lower = -kInfinity, .upper = 2.0}},
    });
}

Model shared()
{
    const Variable half = continuous(0.0, kInfinity);
    Equilibrium problem{
        .variables = {half, half, half},
        .objective = separable({1.0, 2.0, 3.0}, {0.5, 0.5, 0.5}),
        .rows = {{.function = weighted({1.0, 1.0, 1.0}), .lower = 6.0, .upper = 6.0}},
    };
    for (Index j = 0; j < 3; ++j)
    {
        problem.rows.push_back({.function = variable(j), .lower = -kInfinity, .upper = 5.0});
    }
    return model_of(problem);
}

Model threshold()
{
    return model_of({
        .variables = {continuous(0.0, kInfinity)},
        .objective = weighted({1.0}),
        .rows = {{.function = weighted({7.0}), .lower = 7.0}},
    });
}

class ProvedTest : public testing::Test
{
  protected:
    void SetUp() override { biyos::solver::add_bricks(env.registry(), env.pool()); }

    Result solve(const Model &model)
    {
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session);
    }

    Result stopped(const Model &model)
    {
        env.options().set_int(Option::IterationLimit, 1);
        Result result = solve(model);
        EXPECT_EQ(result.termination, TerminationStatus::IterationLimit);
        EXPECT_EQ(result.claim, Claim::None);
        return result;
    }

    Env env;
};

TEST_F(ProvedTest, Squares)
{
    env.options().set_int(Option::Stopping, BIYOS_STOP_GAP);
    const std::array models{formula_model(around(1.0, kColumns), {squares<1>}),
                            formula_model(around(kFar, kColumns), {squares<kFar>}),
                            formula_model(around(kFar / 2, 2), {coupled})};
    for (const Model &model : models)
    {
        const Result result = solve(model);
        EXPECT_EQ(result.termination, TerminationStatus::Optimal);
        EXPECT_EQ(result.claim, Claim::Global);
        EXPECT_LE(result.bound, result.objective);
    }
}

TEST_F(ProvedTest, Stopped)
{
    const Result least = stopped(formula_model(around(0.0, 1), {valley}));
    EXPECT_LE(least.bound, kLowest);
    EXPECT_TRUE(std::isfinite(least.bound));
    const Result most = stopped(peak());
    EXPECT_GE(most.bound, -kLowest);
    EXPECT_TRUE(std::isfinite(most.bound));
}

TEST_F(ProvedTest, Infeasible)
{
    env.options().set_bool(Option::PropTighten, false);
    const std::array rows{
        Constraint{.function = 1, .lower = -kInfinity, .upper = std::exp(-kReach) / 2.0}};
    std::vector<Variable> columns = around(0.0, 1);
    columns.push_back(integer(0.0, 1.0));
    const Result result = solve(formula_model(columns, {valley, exponential}, rows));
    EXPECT_EQ(result.termination, TerminationStatus::Infeasible);
    EXPECT_EQ(result.claim, Claim::Global);
    EXPECT_EQ(result.bound, kInfinity);
}

TEST_F(ProvedTest, Halfline)
{
    for (const Model &model : {capped(), shared(), threshold()})
    {
        for (const bool presolve : {true, false})
        {
            env.options().set_bool(Option::Presolve, presolve);
            const Result result = solve(model);
            EXPECT_EQ(result.termination, TerminationStatus::Optimal);
            EXPECT_EQ(result.claim, Claim::Global);
        }
    }
}

TEST_F(ProvedTest, Unproved)
{
    const Result result = stopped(formula_model(around(0.0, 1), {wave}));
    EXPECT_EQ(result.bound, -kInfinity);
}

}
