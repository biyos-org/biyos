#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"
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
#include <initializer_list>
#include <tuple>
#include <vector>

namespace
{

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
using biyos::Session;
using biyos::TerminationStatus;
using biyos::Variable;
using biyos::VariableKind;
using biyos::solver::Result;
using biyos::test::add_objective;
using biyos::test::continuous;
using biyos::test::kHuge;
using biyos::test::kUnderflow;
using biyos::test::punctured;

constexpr Real kCeiling = 50.0;
constexpr Real kWeight = 1000.0;

using Reals = std::vector<Real>;
using Build = Offset (*)(Model &, Offset);

struct Shape
{
    const char *name;
    Build operation;
    Build argument;
    Real at = 1.0;
};

Offset node(Model &model, int op, std::initializer_list<Offset> children, const Reals &values = {})
{
    return model.add_node(op, std::vector<Offset>(children), values);
}

Offset number(Model &model, Real value)
{
    return node(model, BIYOS_OP_CONST, {}, {value});
}

Offset decay(Model &model, Offset x)
{
    return node(model, BIYOS_OP_EXP, {node(model, BIYOS_OP_NEG, {x})});
}

Offset vanishing(Model &model, Offset x)
{
    const Offset scaled = node(model, BIYOS_OP_SUM, {x}, {0.0, -kUnderflow});
    return node(model, BIYOS_OP_NEG, {node(model, BIYOS_OP_EXP, {scaled})});
}

Offset cancelled(Model &model, Offset x)
{
    return node(model, BIYOS_OP_SUM, {x, x, x, x, x}, {0.0, kHuge, 9.0, 9.0, -kHuge, -20.0});
}

Offset shrunk(Model &model, Offset x)
{
    return node(model, BIYOS_OP_SUM, {cancelled(model, x)}, {-1.0, 0.1});
}

Offset absorbed(Model &model, Offset x)
{
    return node(model, BIYOS_OP_SUM, {x, x, x, x}, {0.0, kHuge, 1.0, -kHuge, -1.0});
}

Offset least(Model &model, Offset x)
{
    const Offset scaled = node(model, BIYOS_OP_SUM, {x}, {0.0, 1.0 / kHuge});
    return node(model, BIYOS_OP_EXP, {scaled});
}

Offset itself(Model &, Offset x)
{
    return x;
}

template <int operation> Offset applied(Model &model, Offset x)
{
    return node(model, operation, {x});
}

Offset ratio(Model &model, Offset x)
{
    return node(model, BIYOS_OP_DIV, {number(model, 0.0), x});
}

Offset power(Model &model, Offset x)
{
    return node(model, BIYOS_OP_CPOW, {x}, {1.5});
}

Offset raised(Model &model, Offset x)
{
    return node(model, BIYOS_OP_POW, {x, number(model, 1.5)});
}

Offset branch(Model &model, Offset x)
{
    const Offset condition = node(model, BIYOS_OP_GE, {x, number(model, 0.0)});
    const Offset first = model.add_variable_node(0);
    const Offset other = node(model, BIYOS_OP_LOG, {node(model, BIYOS_OP_NEG, {first})});
    return node(model, BIYOS_OP_IF, {condition, first, other});
}

Offset opposite(Model &model, Offset x)
{
    return node(model, BIYOS_OP_DIV, {number(model, -1.0), x});
}

Offset grown(Model &model, Offset x)
{
    return cancelled(model, node(model, BIYOS_OP_EXP, {x}));
}

Offset dented(Model &model, Offset x)
{
    const Offset hole = node(model, BIYOS_OP_EXP, {opposite(model, x)});
    return node(model,
                BIYOS_OP_SUM,
                {hole, node(model, BIYOS_OP_CPOW, {x}, {2.0})},
                {0.0, 1.0, 1.0});
}

constexpr Shape kRatio{.name = "ratio", .operation = ratio, .argument = absorbed};
constexpr Shape kPower{.name = "power", .operation = power, .argument = vanishing};
constexpr Shape kRaised{.name = "raised", .operation = raised, .argument = vanishing};

constexpr Shape kLog{.name = "log", .operation = applied<BIYOS_OP_LOG>, .argument = itself};
constexpr Shape kGrown{.name = "grown", .operation = applied<BIYOS_OP_LOG>, .argument = grown};
constexpr Shape kDent{.name = "dent", .operation = dented, .argument = itself};
constexpr Shape kHole{
    .name = "hole",
    .operation = applied<BIYOS_OP_EXP>,
    .argument = opposite,
    .at = 0.0,
};

constexpr std::array kInside{
    Shape{.name = "acos", .operation = applied<BIYOS_OP_ACOS>, .argument = decay},
    Shape{.name = "asin", .operation = applied<BIYOS_OP_ASIN>, .argument = decay},
    kLog,
    Shape{.name = "sqrt", .operation = applied<BIYOS_OP_SQRT>, .argument = itself},
    Shape{.name = "ratio", .operation = ratio, .argument = decay},
    Shape{.name = "power", .operation = power, .argument = itself, .at = 0.0},
    Shape{.name = "raised", .operation = raised, .argument = itself, .at = 0.0},
    Shape{.name = "branch", .operation = branch, .argument = itself},
};

constexpr std::array kAcross{
    Shape{.name = "acos", .operation = applied<BIYOS_OP_ACOS>, .argument = shrunk},
    Shape{.name = "asin", .operation = applied<BIYOS_OP_ASIN>, .argument = shrunk},
    Shape{.name = "log", .operation = applied<BIYOS_OP_LOG>, .argument = cancelled},
    Shape{.name = "sqrt", .operation = applied<BIYOS_OP_SQRT>, .argument = cancelled},
    kRatio,
    kPower,
    kRaised,
    Shape{.name = "branch", .operation = branch, .argument = cancelled},
};

constexpr std::array kZeros{kRatio, kPower, kRaised};

constexpr std::array kEdge{
    Shape{.name = "acos", .operation = applied<BIYOS_OP_ACOS>, .argument = least},
    Shape{.name = "sqrt", .operation = applied<BIYOS_OP_SQRT>, .argument = vanishing},
};

Variable whole(Real lower, Real upper) noexcept
{
    return {.kind = VariableKind::Integer, .lower = lower, .upper = upper};
}

Variable step_from(Real lower)
{
    return continuous(lower, std::nextafter(lower, kInfinity));
}

Model model_with(const Shape &shape, const Variable &x)
{
    Model model;
    model.add_variables(std::array{x});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    const Offset argument = shape.argument(model, model.add_variable_node(0));
    const Offset root = shape.operation(model, argument);
    model.attach_expressions(std::array<Index, 1>{1}, std::array{root});
    return model;
}

void hold(Model &model, Index function, Real upper)
{
    model.add_constraints(
        std::array{Constraint{.function = function, .lower = -kInfinity, .upper = upper}});
}

Model row_of(const Shape &shape, const Variable &x, Real upper = kCeiling)
{
    Model model = model_with(shape, x);
    hold(model, 1, upper);
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model mixed_of(const Shape &shape)
{
    Model model = model_with(shape, whole(shape.at, shape.at));
    model.add_variables(std::array{continuous(0.0, 1.0)});
    model.add_functions(
        std::array{0.0},
        std::array<Offset, 2>{0, 2},
        {{.variable = 0, .coefficient = kWeight}, {.variable = 1, .coefficient = 1.0}});
    hold(model, 1, kCeiling);
    add_objective(model, 2, ObjectiveSense::Minimize);
    return model;
}

Model objective_of(const Shape &shape, const Variable &x)
{
    Model model = model_with(shape, x);
    add_objective(model, 1, ObjectiveSense::Minimize);
    return model;
}

Model user_row()
{
    Model model = punctured(nullptr);
    model.set_variables(std::array<Index, 1>{0}, std::array{whole(1.0, 3.0)});
    model.add_functions(std::array{0.0},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    hold(model, 0, kHuge);
    add_objective(model, 1, ObjectiveSense::Minimize);
    return model;
}

void expect_ended(const Result &result, TerminationStatus status, Claim claim)
{
    EXPECT_EQ(result.termination, status);
    EXPECT_EQ(result.claim, claim);
    EXPECT_EQ(result.report.status, status);
    EXPECT_EQ(result.report.claim, claim);
}

class ModelTest : public testing::Test
{
  protected:
    void prepare(bool presolve)
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.options().set_bool(Option::Presolve, presolve);
    }

    Result solve(const Model &model)
    {
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session);
    }

    Env env;
};

class DefinedTest : public ModelTest,
                    public testing::WithParamInterface<std::tuple<bool, VariableKind>>
{
  protected:
    void SetUp() override { prepare(std::get<bool>(GetParam())); }

    Variable fixed(const Shape &shape) const
    {
        const VariableKind kind = std::get<VariableKind>(GetParam());
        return {.kind = kind, .lower = shape.at, .upper = shape.at};
    }
};

class AnswerTest : public ModelTest, public testing::WithParamInterface<bool>
{
  protected:
    void SetUp() override { prepare(GetParam()); }
};

TEST_P(DefinedTest, Inside)
{
    for (const Shape &shape : kInside)
    {
        SCOPED_TRACE(shape.name);
        const Result result = solve(row_of(shape, fixed(shape)));
        expect_ended(result, TerminationStatus::Optimal, Claim::Global);
        EXPECT_EQ(result.point.x, Reals{shape.at});
    }
}

TEST_P(DefinedTest, Across)
{
    for (const Shape &shape : kAcross)
    {
        SCOPED_TRACE(shape.name);
        const Result result = solve(row_of(shape, fixed(shape)));
        expect_ended(result, TerminationStatus::LocallySolved, Claim::Local);
        EXPECT_EQ(result.point.x, Reals{shape.at});
    }
}

TEST_P(DefinedTest, Edge)
{
    for (const Shape &shape : kEdge)
    {
        SCOPED_TRACE(shape.name);
        EXPECT_NE(solve(row_of(shape, fixed(shape))).claim, Claim::Global);
    }
}

TEST_P(DefinedTest, Missed)
{
    for (const Shape &shape : kZeros)
    {
        SCOPED_TRACE(shape.name);
        const Result result = solve(row_of(shape, fixed(shape), -1.0));
        expect_ended(result, TerminationStatus::Infeasible, Claim::Global);
    }
}

TEST_P(DefinedTest, Free)
{
    for (const Shape &shape : kAcross)
    {
        SCOPED_TRACE(shape.name);
        const Result result = solve(row_of(shape, fixed(shape), kInfinity));
        expect_ended(result, TerminationStatus::Optimal, Claim::Global);
    }
}

TEST_P(DefinedTest, Objective)
{
    for (const Shape &shape : kAcross)
    {
        SCOPED_TRACE(shape.name);
        const Result result = solve(objective_of(shape, fixed(shape)));
        expect_ended(result, TerminationStatus::LocallySolved, Claim::Local);
    }
}

TEST_P(DefinedTest, Hole)
{
    const Result result = solve(objective_of(kHole, fixed(kHole)));
    expect_ended(result, TerminationStatus::NotSolved, Claim::None);
    EXPECT_EQ(result.point.x, Reals{0.0});
}

TEST_P(AnswerTest, Step)
{
    for (const Shape &shape : kAcross)
    {
        SCOPED_TRACE(shape.name);
        const Result result = solve(row_of(shape, step_from(shape.at)));
        expect_ended(result, TerminationStatus::LocallySolved, Claim::Local);
    }
    const Result result = solve(row_of(kLog, step_from(kLog.at)));
    expect_ended(result, TerminationStatus::Optimal, Claim::Global);
}

TEST_P(AnswerTest, Zeros)
{
    const Result result = solve(row_of(kGrown, continuous(-0.0, 0.0)));
    expect_ended(result, TerminationStatus::LocallySolved, Claim::Local);
}

TEST_P(AnswerTest, Hole)
{
    const Result held = solve(row_of(kHole, whole(0.0, 1.0), 0.5));
    expect_ended(held, TerminationStatus::NotSolved, Claim::None);
    EXPECT_EQ(held.point.x, Reals{0.0});
    const Result free = solve(row_of(kHole, whole(0.0, 1.0), kInfinity));
    expect_ended(free, TerminationStatus::Optimal, Claim::Global);
}

TEST_P(AnswerTest, Dent)
{
    const Result result = solve(objective_of(kDent, continuous(-1.0, 1.0)));
    expect_ended(result, TerminationStatus::NotSolved, Claim::None);
}

TEST_P(AnswerTest, Unconverged)
{
    env.options().set_int(Option::IterationLimit, 1);
    expect_ended(solve(mixed_of(kRatio)), TerminationStatus::NotSolved, Claim::None);
    expect_ended(solve(mixed_of(kLog)), TerminationStatus::Optimal, Claim::Global);
}

TEST_P(AnswerTest, Callback)
{
    const Result result = solve(user_row());
    expect_ended(result, TerminationStatus::Optimal, Claim::Global);
    EXPECT_EQ(result.point.x, Reals{1.0});
}

INSTANTIATE_TEST_SUITE_P(Presolve,
                         DefinedTest,
                         testing::Combine(testing::Bool(),
                                          testing::Values(VariableKind::Continuous,
                                                          VariableKind::Integer)));
INSTANTIATE_TEST_SUITE_P(Presolve, AnswerTest, testing::Bool());

}
