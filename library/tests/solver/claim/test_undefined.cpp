#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"
#include "mixed.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <array>
#include <span>
#include <string_view>
#include <vector>

namespace
{

using biyos::Checking;
using biyos::Claim;
using biyos::Constraint;
using biyos::Env;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Request;
using biyos::ResultStatus;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::Variable;
using biyos::solver::Result;
using biyos::test::add_objective;
using biyos::test::continuous;
using biyos::test::integer;
using biyos::test::tilted;

constexpr std::array kCheckings{Checking::None, Checking::Cheap, Checking::Full};
constexpr std::array kSenses{ObjectiveSense::Minimize, ObjectiveSense::Maximize};
constexpr Index kLinear = 0;
constexpr Index kShape = 1;
constexpr Real kLimit = 5.17;
constexpr Real kNear = 1e-5;

struct Range
{
    Real lower;
    Real upper;
};

constexpr Range kFree{.lower = -kInfinity, .upper = kInfinity};
constexpr std::array kRanges{Range{.lower = kLimit, .upper = kInfinity},
                             Range{.lower = -kInfinity, .upper = kLimit},
                             Range{.lower = -kLimit, .upper = kLimit}};

struct Shape
{
    std::string_view name;
    int operation;
    std::vector<Index> children;
    std::vector<Real> values;
    Real pole;
};

const std::vector<Shape> kShapes{
    {.name = "quotient", .operation = BIYOS_OP_DIV, .children = {0, 1}, .values = {}, .pole = 0.0},
    {.name = "logarithm", .operation = BIYOS_OP_LOG, .children = {1}, .values = {}, .pole = 0.0},
    {.name = "power", .operation = BIYOS_OP_CPOW, .children = {1}, .values = {-1.0}, .pole = 0.0},
    {.name = "exponential",
     .operation = BIYOS_OP_EXP,
     .children = {1},
     .values = {},
     .pole = 1000.0},
    {.name = "root", .operation = BIYOS_OP_SQRT, .children = {1}, .values = {}, .pole = -1.0},
};

struct Goal
{
    std::string_view name;
    Model model;
    Real best;
    Claim reduced;
};

int infinite(const Request &, std::span<Real> values, void *)
{
    values[0] = kInfinity;
    return 0;
}

int flat(const Request &, std::span<Real> values, void *)
{
    values[0] = 0.0;
    return 0;
}

std::array<Variable, 2> variables_at(Real pole)
{
    return {integer(pole, pole + 0.5), continuous(pole, pole)};
}

Model plain(const Variable &variable)
{
    Model model;
    model.add_variables(std::array{continuous(1.0, 1.0), variable});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 1},
                        {{.variable = 1, .coefficient = 1.0}});
    return model;
}

Model shaped(const Shape &shape, const Variable &variable)
{
    Model model = plain(variable);
    std::vector<Offset> children;
    for (const Index child : shape.children)
    {
        children.push_back(model.add_variable_node(child));
    }
    const std::array root{model.add_node(shape.operation, children, shape.values)};
    model.attach_expressions(std::array{kShape}, root);
    return model;
}

Model called(const Variable &variable)
{
    Model model = plain(variable);
    const Index callback = model.add_callback(std::array{kShape}, nullptr);
    model.set_callback_function(callback, infinite);
    model.set_callback_jacobian(callback, std::array{kShape}, std::array<Index, 1>{1}, flat);
    return model;
}

Model constrained(Model model, Range range, ObjectiveSense sense)
{
    add_objective(model, kLinear, sense);
    model.add_constraints(
        std::array{Constraint{.function = kShape, .lower = range.lower, .upper = range.upper}});
    return model;
}

Model priced(Model model, ObjectiveSense sense)
{
    add_objective(model, kShape, sense);
    return model;
}

Model extended(Model model, int operation, std::span<const Real> values, Real pole)
{
    const Index row = model.n_functions();
    model.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
    const std::array column{model.add_variable_node(0)};
    const std::array shifted{model.add_node(BIYOS_OP_SUM, column, std::array{-pole, 1.0})};
    const std::array root{model.add_node(operation, shifted, values)};
    model.attach_expressions(std::array{row}, root);
    model.add_constraints(
        std::array{Constraint{.function = row, .lower = kFree.lower, .upper = kFree.upper}});
    return model;
}

Model powered(Real exponent)
{
    Model model;
    model.add_variables(std::array{integer(0.0, 2.0)});
    model.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
    const std::array column{model.add_variable_node(0)};
    const std::array root{model.add_node(BIYOS_OP_CPOW, column, std::array{exponent})};
    model.attach_expressions(std::array{kLinear}, root);
    add_objective(model, kLinear, ObjectiveSense::Maximize);
    return model;
}

std::vector<Goal> goals()
{
    constexpr std::array inverse{-1.0};
    return {{.name = "square",
             .model = extended(powered(2.0), BIYOS_OP_LOG, {}, 1.5),
             .best = 4.0,
             .reduced = Claim::Local},
            {.name = "tilted",
             .model = extended(tilted(), BIYOS_OP_LOG, {}, 1.5),
             .best = -2.0,
             .reduced = Claim::Global},
            {.name = "cube",
             .model = extended(powered(3.0), BIYOS_OP_CPOW, inverse, 1.0),
             .best = 8.0,
             .reduced = Claim::Local}};
}

class UndefinedTest : public testing::Test
{
  protected:
    void SetUp() override { biyos::solver::add_bricks(env.registry(), env.pool()); }

    Result solve(const Model &model)
    {
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session);
    }

    template <typename Check> void each_row(const Model &model, Check check)
    {
        for (const Range range : kRanges)
        {
            for (const ObjectiveSense sense : kSenses)
            {
                check(constrained(model, range, sense));
            }
        }
    }

    template <typename Check> void each_checking(const Model &model, Check check)
    {
        for (const Checking checking : kCheckings)
        {
            env.options().set_int(Option::Checking, static_cast<int>(checking));
            each_presolve(model, check);
        }
    }

    template <typename Check> void each_presolve(const Model &model, Check check)
    {
        for (const bool presolve : {false, true})
        {
            SCOPED_TRACE(presolve ? "with presolve" : "without presolve");
            env.options().set_bool(Option::Presolve, presolve);
            check(solve(model));
        }
    }

    Env env;
};

void expect_silent(const Result &result)
{
    EXPECT_EQ(result.claim, Claim::None);
    EXPECT_NE(result.primal, ResultStatus::Feasible);
    EXPECT_NE(result.termination, TerminationStatus::Optimal);
    EXPECT_NE(result.termination, TerminationStatus::Infeasible);
}

void expect_unclaimed(const Result &result)
{
    EXPECT_EQ(result.claim, Claim::None);
}

void expect_optimal(const Result &result)
{
    EXPECT_EQ(result.termination, TerminationStatus::Optimal);
    EXPECT_EQ(result.primal, ResultStatus::Feasible);
    EXPECT_EQ(result.claim, Claim::Global);
}

void expect_best(const Result &result, Real best, Claim claim)
{
    EXPECT_NEAR(result.objective, best, kNear);
    EXPECT_EQ(result.claim, claim);
}

void expect_beside(const Result &result)
{
    EXPECT_EQ(result.primal, ResultStatus::Feasible);
    EXPECT_EQ(result.point.x.back(), 1.0);
}

TEST_F(UndefinedTest, Row)
{
    env.options().set_bool(Option::PropTighten, false);
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(shape.name);
        for (const Variable &variable : variables_at(shape.pole))
        {
            const Model model = shaped(shape, variable);
            each_row(model, [&](const Model &row) { each_checking(row, expect_silent); });
        }
    }
}

TEST_F(UndefinedTest, Objective)
{
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(shape.name);
        for (const Variable &variable : variables_at(shape.pole))
        {
            const Model model = shaped(shape, variable);
            for (const ObjectiveSense sense : kSenses)
            {
                each_checking(priced(model, sense), expect_unclaimed);
            }
        }
    }
}

TEST_F(UndefinedTest, Callback)
{
    env.options().set_int(Option::Checking, static_cast<int>(Checking::None));
    for (const Variable &variable : variables_at(0.0))
    {
        const Model model = called(variable);
        each_row(model, [&](const Model &row) { each_presolve(row, expect_silent); });
        for (const ObjectiveSense sense : kSenses)
        {
            each_presolve(priced(model, sense), expect_unclaimed);
        }
    }
}

TEST_F(UndefinedTest, Free)
{
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(shape.name);
        const Model model = shaped(shape, integer(shape.pole, shape.pole + 0.5));
        each_checking(constrained(model, kFree, ObjectiveSense::Minimize), expect_optimal);
    }
}

TEST_F(UndefinedTest, Integers)
{
    for (const Goal &goal : goals())
    {
        SCOPED_TRACE(goal.name);
        env.options().set_bool(Option::Presolve, false);
        expect_best(solve(goal.model), goal.best, Claim::Local);
        env.options().set_bool(Option::Presolve, true);
        expect_best(solve(goal.model), goal.best, goal.reduced);
    }
}

TEST_F(UndefinedTest, Beside)
{
    const Shape &quotient = kShapes.front();
    const Range range{.lower = 0.3, .upper = kInfinity};
    const Model model = shaped(quotient, integer(0.0, 2.0));
    each_presolve(constrained(model, range, ObjectiveSense::Minimize), expect_beside);
}

}
