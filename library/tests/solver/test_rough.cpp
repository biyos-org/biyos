#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"
#include "formula.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "refusal.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Constraint;
using biyos::Env;
using biyos::ErrorKind;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Request;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::solver::Result;
using biyos::test::affine;
using biyos::test::continuous;
using biyos::test::failure;
using biyos::test::formula_model;
using biyos::test::Nodes;
using biyos::test::power;
using biyos::test::unary;

using Reals = std::vector<Real>;

constexpr Real kNear = 1e-5;
constexpr Real kWide = 10.0;
constexpr std::string_view kMoved = "the model is not smooth at the start, so the start moves";

Offset bowl(Model &model, Nodes x)
{
    return affine(model, 0.0, {power(model, x[0], 2.0), power(model, x[1], 2.0)}, {1.0, 2.0});
}

Offset distance(Model &model, Nodes x)
{
    const Offset squares =
        affine(model, 0.0, {power(model, x[0], 2.0), power(model, x[1], 2.0)}, {1.0, 1.0});
    return unary(model, BIYOS_OP_SQRT, squares);
}

Model apart()
{
    const std::array rows{Constraint{.function = 1, .lower = 1.0, .upper = kInfinity}};
    return formula_model(std::vector(2, continuous(-kWide, kWide)), {bowl, distance}, rows);
}

int length(const Request &request, std::span<Real> out, void *)
{
    out[0] = std::hypot(request.x[0], request.x[1]);
    return 0;
}

int heading(const Request &request, std::span<Real> out, void *)
{
    const Real norm = std::hypot(request.x[0], request.x[1]);
    out[0] = request.x[0] / norm;
    out[1] = request.x[1] / norm;
    return 0;
}

Model called()
{
    const std::array covered{1};
    Model model = formula_model(std::vector(2, continuous(-kWide, kWide)), {bowl}, {});
    model.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
    const Index callback = model.add_callback(covered, nullptr);
    model.set_callback_function(callback, length);
    model.set_callback_jacobian(callback, std::array{1, 1}, std::array{0, 1}, heading);
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 1.0, .upper = kInfinity}});
    return model;
}

class RoughTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        const auto keep = [this](const Event &event) { texts.push_back(event.text); };
        env.events().add_hook(EventKind::Message, EventLevel::Info, keep);
    }

    Result solve(const Reals &start, const Model &model = apart())
    {
        texts.clear();
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session, start);
    }

    bool moved() const { return std::ranges::count(texts, kMoved) == 1; }

    Env env;
    std::vector<std::string> texts;
};

}

TEST_F(RoughTest, Start)
{
    const Result result = solve({0.0, 0.0});
    EXPECT_EQ(result.termination, TerminationStatus::LocallySolved);
    EXPECT_EQ(result.claim, Claim::Local);
    EXPECT_NEAR(result.objective, 1.0, kNear);
    EXPECT_TRUE(moved());
}

TEST_F(RoughTest, Smooth)
{
    const Result result = solve({0.5, 0.5});
    EXPECT_EQ(result.termination, TerminationStatus::LocallySolved);
    EXPECT_FALSE(moved());
}

TEST_F(RoughTest, Callback)
{
    const std::string message = failure([&] { solve({0.0, 0.0}, called()); }, ErrorKind::Callback);
    EXPECT_NE(message.find("callback 0"), std::string::npos) << message;
    EXPECT_FALSE(moved());
}

TEST_F(RoughTest, Unchecked)
{
    env.options().set_int(Option::Checking, BIYOS_CHK_NONE);
    const Result result = solve({0.0, 0.0}, called());
    EXPECT_EQ(result.termination, TerminationStatus::LocallySolved);
    EXPECT_NEAR(result.objective, 1.0, kNear);
    EXPECT_TRUE(moved());
}

TEST_F(RoughTest, Repeat)
{
    const Result first = solve({0.0, 0.0});
    const Result second = solve({0.0, 0.0});
    EXPECT_EQ(first.point.x, second.point.x);
    env.options().set_int(Option::Seed, 1);
    EXPECT_NE(solve({0.0, 0.0}).point.x, first.point.x);
}
