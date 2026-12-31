#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "edges.hpp"
#include "equilibrium.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "pinned.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::identical;
using biyos::kInfinity;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Option;
using biyos::Real;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::solver::Result;
using biyos::stopping::check_of;
using biyos::stopping::kIterations;
using biyos::stopping::kStrong;
using biyos::stopping::Verdict;
using biyos::test::bowl;
using biyos::test::continuous;
using biyos::test::field_of;
using biyos::test::model_of;
using biyos::test::ring;
using biyos::test::separable;
using biyos::test::variable;
using biyos::test::weighted;

constexpr std::string_view kOpen = "the convergence tests pass and the gap is still open";

Model parabola()
{
    return model_of({
        .variables = {continuous(-2.0, 3.0)},
        .objective = separable({-1.1812299773832875}, {1.468457084694844}),
    });
}

Model corner()
{
    return model_of({
        .variables = {continuous(0.0, kInfinity), continuous(0.0, kInfinity)},
        .objective = separable({-1000.0, -1000.0}, {100.0, 600.0}),
        .relations = {{.function = variable(0),
                       .lower = 0.0,
                       .upper = 1.0,
                       .multiplier = weighted({-0.07, -1.0})},
                      {.function = variable(0),
                       .lower = 0.0,
                       .upper = kInfinity,
                       .multiplier = weighted({0.09, 1.0})}},
    });
}

std::vector<Model> models()
{
    return {parabola(),
            corner(),
            bowl(ObjectiveSense::Minimize, 1.0),
            bowl(ObjectiveSense::Minimize, -1.0),
            bowl(ObjectiveSense::Minimize, 1.0, 3.0),
            ring(2.0, -kInfinity, 1.0),
            ring(0.2, 1.0, kInfinity),
            biyos::test::upper_bound(),
            biyos::test::exponential(),
            biyos::test::quadratic(ObjectiveSense::Minimize),
            biyos::test::wave()};
}

class ClosingTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.events().add_hook(EventKind::Message, EventLevel::Debug, watch());
        env.events().add_hook(EventKind::Iteration, EventLevel::Info, follow());
    }

    biyos::Hook follow()
    {
        return [this](const Event &event) { last = std::stod(field_of(event, "iter")); };
    }

    biyos::Hook watch()
    {
        return [this](const Event &event) { note(event); };
    }

    void note(const Event &event)
    {
        if (event.text != kOpen)
        {
            return;
        }
        ++openings;
        if (interrupts)
        {
            env.interrupt().request();
        }
    }

    Result solve(const Model &model, int preset)
    {
        env.options().set_int(Option::Stopping, preset);
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session);
    }

    Env env;
    bool interrupts = false;
    int openings = 0;
    Real last = 0.0;
};

Real ran_of(const Result &result)
{
    return check_of(result.report, kIterations).value;
}

void expect_same(const Result &found, const Result &expected)
{
    EXPECT_EQ(found.termination, expected.termination);
    EXPECT_EQ(found.claim, expected.claim);
    EXPECT_EQ(ran_of(found), ran_of(expected));
    EXPECT_TRUE(identical(found.objective, expected.objective));
    EXPECT_TRUE(identical(found.bound, expected.bound));
    EXPECT_TRUE(std::ranges::equal(found.point.x, expected.point.x, identical));
}

}

TEST_F(ClosingTest, Proved)
{
    const Result first = solve(parabola(), BIYOS_STOP_KKT);
    EXPECT_EQ(first.termination, TerminationStatus::Optimal);
    expect_same(solve(parabola(), BIYOS_STOP_AUTO), first);
    EXPECT_EQ(openings, 0);
}

TEST_F(ClosingTest, Interrupted)
{
    const Model model = bowl(ObjectiveSense::Minimize, 1.0);
    const Result first = solve(model, BIYOS_STOP_KKT);
    EXPECT_EQ(first.termination, TerminationStatus::LocallySolved);
    EXPECT_GT(first.bound, -kInfinity);
    interrupts = true;
    expect_same(solve(model, BIYOS_STOP_AUTO), first);
    EXPECT_EQ(openings, 1);
}

TEST_F(ClosingTest, Strong)
{
    const Result result = solve(corner(), BIYOS_STOP_AUTO);
    EXPECT_EQ(openings, 1);
    EXPECT_EQ(result.termination, TerminationStatus::LocallySolved);
    EXPECT_EQ(result.claim, Claim::Local);
    EXPECT_EQ(check_of(result.report, kStrong).verdict, Verdict::Passed);
}

TEST_F(ClosingTest, Never)
{
    const std::vector<Model> tried = models();
    for (const Real gap : {1e-4, 1e-6, 1e-8, 1e-10})
    {
        env.options().set_double(Option::GapRel, gap);
        for (std::size_t k = 0; k < tried.size(); ++k)
        {
            SCOPED_TRACE(testing::Message() << gap << " " << k);
            const Result first = solve(tried[k], BIYOS_STOP_KKT);
            const Result result = solve(tried[k], BIYOS_STOP_AUTO);
            EXPECT_GE(result.claim, first.claim);
            EXPECT_GE(result.bound, first.bound);
            EXPECT_EQ(ran_of(result), last);
        }
    }
    EXPECT_GT(openings, 0);
}
