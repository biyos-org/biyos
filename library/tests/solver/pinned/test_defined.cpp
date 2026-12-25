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
#include <initializer_list>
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
using biyos::solver::Result;
using biyos::test::add_objective;
using biyos::test::continuous;
using biyos::test::kHuge;
using biyos::test::kUnderflow;

constexpr Real kCeiling = 50.0;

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

constexpr Shape kRatio{.name = "ratio", .operation = ratio, .argument = absorbed};
constexpr Shape kPower{.name = "power", .operation = power, .argument = vanishing};
constexpr Shape kRaised{.name = "raised", .operation = raised, .argument = vanishing};

constexpr std::array kInside{
    Shape{.name = "acos", .operation = applied<BIYOS_OP_ACOS>, .argument = decay},
    Shape{.name = "asin", .operation = applied<BIYOS_OP_ASIN>, .argument = decay},
    Shape{.name = "log", .operation = applied<BIYOS_OP_LOG>, .argument = itself},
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

Model pinned_with(const Shape &shape)
{
    Model model;
    model.add_variables(std::array{continuous(shape.at, shape.at)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    const Offset argument = shape.argument(model, model.add_variable_node(0));
    const Offset root = shape.operation(model, argument);
    model.attach_expressions(std::array<Index, 1>{1}, std::array{root});
    return model;
}

Model row_of(const Shape &shape, Real upper)
{
    Model model = pinned_with(shape);
    model.add_constraints(
        std::array{Constraint{.function = 1, .lower = -kInfinity, .upper = upper}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model objective_of(const Shape &shape)
{
    Model model = pinned_with(shape);
    add_objective(model, 1, ObjectiveSense::Minimize);
    return model;
}

class DefinedTest : public testing::TestWithParam<bool>
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.options().set_bool(Option::Presolve, GetParam());
    }

    Result solve(const Model &model)
    {
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session);
    }

    Env env;
};

TEST_P(DefinedTest, Inside)
{
    for (const Shape &shape : kInside)
    {
        SCOPED_TRACE(shape.name);
        const Result result = solve(row_of(shape, kCeiling));
        EXPECT_EQ(result.termination, TerminationStatus::Optimal);
        EXPECT_EQ(result.claim, Claim::Global);
        EXPECT_EQ(result.point.x, Reals{shape.at});
    }
}

TEST_P(DefinedTest, Across)
{
    for (const Shape &shape : kAcross)
    {
        SCOPED_TRACE(shape.name);
        const Result result = solve(row_of(shape, kCeiling));
        EXPECT_EQ(result.termination, TerminationStatus::LocallySolved);
        EXPECT_EQ(result.claim, Claim::Local);
        EXPECT_EQ(result.point.x, Reals{shape.at});
    }
}

TEST_P(DefinedTest, Edge)
{
    for (const Shape &shape : kEdge)
    {
        SCOPED_TRACE(shape.name);
        EXPECT_NE(solve(row_of(shape, kCeiling)).claim, Claim::Global);
    }
}

TEST_P(DefinedTest, Missed)
{
    for (const Shape &shape : kZeros)
    {
        SCOPED_TRACE(shape.name);
        const Result result = solve(row_of(shape, -1.0));
        EXPECT_EQ(result.termination, TerminationStatus::Infeasible);
        EXPECT_EQ(result.claim, Claim::Global);
    }
}

TEST_P(DefinedTest, Free)
{
    for (const Shape &shape : kAcross)
    {
        SCOPED_TRACE(shape.name);
        const Result result = solve(row_of(shape, kInfinity));
        EXPECT_EQ(result.termination, TerminationStatus::Optimal);
        EXPECT_EQ(result.claim, Claim::Global);
    }
}

TEST_P(DefinedTest, Objective)
{
    for (const Shape &shape : kAcross)
    {
        SCOPED_TRACE(shape.name);
        EXPECT_NE(solve(objective_of(shape)).claim, Claim::Global);
    }
}

INSTANTIATE_TEST_SUITE_P(Presolve, DefinedTest, testing::Bool());

}
