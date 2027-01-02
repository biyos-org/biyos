#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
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

#include <array>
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
using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::to_size;
using biyos::Variable;
using biyos::VariableKind;
using biyos::solver::Result;
using biyos::test::continuous;
using biyos::test::Equilibrium;
using biyos::test::model_of;
using biyos::test::separable;
using biyos::test::variable;
using biyos::test::weighted;

using Reals = std::vector<Real>;

constexpr std::string_view kLeft = "the point is a saddle and the solve leaves it";
constexpr Index kWide = 30;

Model wide(Real most)
{
    std::vector<Variable> variables(to_size(kWide), continuous(0.0, kInfinity));
    variables.push_back(continuous(-most, most));
    Reals costs(variables.size(), 1.0);
    costs.back() = 0.0;
    Reals squares(variables.size());
    squares.back() = 1.0;
    return model_of({
        .variables = std::move(variables),
        .objective = weighted(costs),
        .rows = {{.function = separable(Reals(squares.size()), squares),
                  .lower = -1.0,
                  .upper = kInfinity}},
    });
}

Model missed(const Variable &second)
{
    Model model = model_of({
        .variables = {continuous(-2.0, 2.0), second, continuous(0.0, 1.0)},
        .objective = weighted({0.0, 0.0, 0.0}),
        .rows = {{.function = separable(Reals(3), {1.0, 0.0, 0.0}),
                  .lower = 1.0,
                  .upper = kInfinity},
                 {.function = weighted({0.0, 1.0, 1.0}), .lower = 3.0, .upper = kInfinity}},
    });
    model.set_starts(Family::Variable, std::array<Index, 1>{0}, std::array<Real, 1>{0.0});
    return model;
}

Model shared()
{
    Model model = model_of(Equilibrium{
        .variables = {continuous(-kInfinity, 4.0),
                      continuous(-1.0, kInfinity),
                      continuous(-5.0, kInfinity)},
        .objective = {.quadratic = {{0, 2, 3.0}, {1, 2, -0.5}, {2, 2, 2.5}}},
        .rows = {{.function = {.quadratic = {{1, 2, -1.5}, {0, 2, 3.0}}}}},
        .relations = {{.function = variable(2), .multiplier = {.linear = {{0, 1.0}, {1, -1.25}}}},
                      {.function = variable(2), .multiplier = {.linear = {{0, 1.0}, {1, -2.25}}}}},
    });
    model.set_starts(Family::Variable, std::array<Index, 3>{0, 1, 2}, std::array<Real, 3>{});
    return model;
}

Offset squared(Model &model, Index variable)
{
    const std::array factors{model.add_variable_node(variable), model.add_variable_node(variable)};
    return model.add_node(BIYOS_OP_PROD, factors, std::array{1.0});
}

Model twin()
{
    Model model = model_of(Equilibrium{
        .variables = {continuous(-5.0, 5.0), continuous(0.0, kInfinity)},
        .objective = {.linear = {{1, 100.0}}, .quadratic = {{0, 0, 1.0}}},
        .rows = {{.function = {.linear = {{1, 1.0}}, .quadratic = {{0, 0, 100.0}}}}},
    });
    const std::array squares{squared(model, 0), squared(model, 0)};
    const std::array fourth{model.add_node(BIYOS_OP_PROD, squares, std::array{50.0})};
    model.attach_expressions(std::array<Index, 1>{0}, fourth);
    model.set_starts(Family::Variable, std::array<Index, 2>{0, 1}, std::array<Real, 2>{0.0, 1.0});
    return model;
}

Model steep()
{
    Model model = model_of(Equilibrium{
        .variables = {continuous(-1.0, 1.0), continuous(0.0, 5.0), continuous(-2.0, 2.0)},
        .objective = {.quadratic = {{0, 2, -3.0}, {1, 1, -2.0}, {2, 2, -1.0}}},
    });
    const std::array square{squared(model, 1)};
    const std::array power{model.add_node(BIYOS_OP_EXP, square, {})};
    const std::array sum{model.add_node(BIYOS_OP_SUM, power, std::array{0.0, -0.25})};
    model.attach_expressions(std::array<Index, 1>{0}, sum);
    model.set_starts(Family::Variable, std::array<Index, 1>{1}, std::array<Real, 1>{1.0});
    return model;
}

Model priced()
{
    return model_of(Equilibrium{
        .variables = {continuous(-kInfinity, kInfinity), continuous(0.0, kInfinity)},
        .objective = {.linear = {{1, 1e6}}, .quadratic = {{0, 0, -1e-4}}},
    });
}

Model hill()
{
    return model_of({
        .variables = {continuous(-kInfinity, kInfinity)},
        .objective = separable({0.0}, {-1.0}),
    });
}

class SaddleTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        const auto note = [this](const Event &event) { left += event.text == kLeft ? 1 : 0; };
        env.events().add_hook(EventKind::Message, EventLevel::Info, note);
    }

    Result solve(Model model)
    {
        Session session(env);
        session.change() = std::move(model);
        return biyos::solver::solve(session);
    }

    Env env;
    int left = 0;
};

}

TEST_F(SaddleTest, Proved)
{
    for (const Real most : {5.0, kInfinity})
    {
        SCOPED_TRACE(most);
        const Result result = solve(wide(most));
        EXPECT_EQ(result.termination, TerminationStatus::Optimal);
        EXPECT_EQ(result.claim, Claim::Global);
        EXPECT_EQ(left, 0);
    }
}

TEST_F(SaddleTest, Refuted)
{
    env.options().set_bool(Option::Presolve, false);
    env.options().set_bool(Option::PropTighten, false);
    const Variable binary{.kind = VariableKind::Binary, .lower = 0.0, .upper = 1.0};
    for (const Variable &second : {continuous(0.0, 1.0), binary})
    {
        const Result result = solve(missed(second));
        EXPECT_EQ(result.termination, TerminationStatus::Infeasible);
        EXPECT_EQ(result.claim, Claim::Global);
        EXPECT_EQ(left, 0);
    }
}

TEST_F(SaddleTest, Unbounded)
{
    env.options().set_int(Option::IterationLimit, 20);
    const Result result = solve(hill());
    EXPECT_EQ(result.termination, TerminationStatus::IterationLimit);
    EXPECT_EQ(result.claim, Claim::None);
    EXPECT_LT(result.objective, -1.0);
    EXPECT_EQ(left, 1);
}

TEST_F(SaddleTest, Charged)
{
    env.options().set_int(Option::IterationLimit, 200);
    const Result result = solve(shared());
    EXPECT_EQ(result.termination, TerminationStatus::LocallySolved);
    EXPECT_EQ(result.claim, Claim::Local);
}

TEST_F(SaddleTest, Twin)
{
    env.options().set_int(Option::IterationLimit, 15);
    const Result result = solve(twin());
    EXPECT_EQ(result.termination, TerminationStatus::LocallySolved);
    EXPECT_EQ(result.claim, Claim::Local);
    EXPECT_EQ(left, 1);
}

TEST_F(SaddleTest, Steep)
{
    const Result result = solve(steep());
    EXPECT_EQ(result.termination, TerminationStatus::LocallySolved);
    EXPECT_EQ(result.claim, Claim::Local);
    EXPECT_EQ(left, 1);
}

TEST_F(SaddleTest, Priced)
{
    env.options().set_int(Option::IterationLimit, 9);
    const Result result = solve(priced());
    EXPECT_EQ(result.termination, TerminationStatus::IterationLimit);
    EXPECT_LT(result.objective, -0.005);
}
