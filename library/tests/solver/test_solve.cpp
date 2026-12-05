#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/stopping/stopping.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <set>
#include <string>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Real;
using biyos::ResultStatus;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::solver::Result;
using biyos::stopping::Check;
using biyos::stopping::Kind;
using biyos::stopping::Verdict;

using Reals = std::vector<Real>;

constexpr Real kNear = 1e-5;

struct Expected
{
    Reals x;
    Reals rows;
    Reals bounds;
    Real objective;
};

void expect_near(const Reals &found, const Reals &expected, const char *what)
{
    ASSERT_EQ(found.size(), expected.size()) << what;
    for (std::size_t i = 0; i < found.size(); ++i)
    {
        EXPECT_NEAR(found[i], expected[i], kNear) << what << " " << i;
    }
}

void expect_solved(const Result &result)
{
    EXPECT_EQ(result.termination, TerminationStatus::LocallySolved);
    EXPECT_EQ(result.report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(result.claim, Claim::Local);
    EXPECT_EQ(result.report.claim, Claim::Local);
    EXPECT_EQ(result.primal, ResultStatus::Feasible);
    EXPECT_EQ(result.dual, ResultStatus::Feasible);
    for (const Check &check : result.report.checks)
    {
        if (check.kind == Kind::Convergence)
        {
            EXPECT_EQ(check.verdict, Verdict::Held) << check.name;
        }
    }
}

void expect_result(const Result &result, const Expected &expected)
{
    expect_solved(result);
    expect_near(result.point.x, expected.x, "x");
    expect_near(result.point.rows, expected.rows, "row");
    expect_near(result.point.bounds, expected.bounds, "bound");
    EXPECT_NEAR(result.objective, expected.objective, kNear);
}

Expected quadratic_optimum(Real objective)
{
    return {.x = {1.5, 0.0, 1.0, 0.5},
            .rows = {-1.5, 1.5},
            .bounds = {0.0, 2.0, 1.5, 0.0},
            .objective = objective};
}

class SolveTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.events().add_hook(EventKind::Span, EventLevel::Info, keep());
    }

    biyos::Hook keep()
    {
        return [this](const Event &event) { spans.insert(event.module + "/" + event.text); };
    }

    Result solve(const Model &model)
    {
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session);
    }

    Env env;
    std::set<std::string> spans;
};

TEST_F(SolveTest, Quadratic)
{
    const Result result = solve(biyos::test::quadratic(ObjectiveSense::Minimize));
    expect_result(result, quadratic_optimum(5.0));
}

TEST_F(SolveTest, Maximize)
{
    const Result result = solve(biyos::test::quadratic(ObjectiveSense::Maximize));
    expect_result(result, quadratic_optimum(-5.0));
}

TEST_F(SolveTest, Exponential)
{
    const Real low = std::exp(-0.5);
    const Real high = std::exp(0.5);
    const Result result = solve(biyos::test::exponential());
    expect_result(result,
                  {.x = {0.5, -0.5},
                   .rows = {low, 0.0},
                   .bounds = {high - low, 0.0},
                   .objective = high + low});
}

TEST_F(SolveTest, Signs)
{
    const Result result = solve(biyos::test::quadratic(ObjectiveSense::Minimize));
    EXPECT_GT(result.point.bounds[1], 0.0);
    EXPECT_GT(result.point.rows[1], 0.0);
    EXPECT_LT(result.point.rows[0], 0.0);
}

TEST_F(SolveTest, Spans)
{
    solve(biyos::test::exponential());
    EXPECT_TRUE(spans.contains("solver/solve"));
    EXPECT_TRUE(spans.contains("solver/problem"));
    EXPECT_TRUE(spans.contains("solver/verify"));
}

}
