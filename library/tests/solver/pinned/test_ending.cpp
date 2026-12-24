#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "equilibrium.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "pinned.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Claim;
using biyos::Env;
using biyos::kInfinity;
using biyos::ObjectiveSense;
using biyos::Option;
using biyos::Real;
using biyos::ResultStatus;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::solver::Result;
using biyos::stopping::check_of;
using biyos::stopping::Verdict;
using biyos::test::Equilibrium;
using biyos::test::model_of;
using biyos::test::pinned_at;
using biyos::test::Row;
using biyos::test::saddle;
using biyos::test::separable;
using biyos::test::sum;
using biyos::test::variable;

using Reals = std::vector<Real>;

constexpr Real kGap = 1e-8;

class PinnedTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.options().set_bool(Option::Presolve, false);
    }

    Result solve(const Equilibrium &problem)
    {
        Session session(env);
        session.change() = model_of(problem);
        return biyos::solver::solve(session);
    }

    Env env;
};

void expect_optimal(const Result &result, Real objective, Real sense = 1.0)
{
    EXPECT_EQ(result.termination, TerminationStatus::Optimal);
    EXPECT_EQ(result.claim, Claim::Global);
    EXPECT_EQ(result.primal, ResultStatus::Feasible);
    EXPECT_EQ(result.dual, ResultStatus::Feasible);
    EXPECT_EQ(result.objective, objective);
    EXPECT_LE(sense * result.bound, sense * objective);
    EXPECT_NEAR(result.bound, objective, kGap);
}

void expect_proved(const Result &result)
{
    EXPECT_EQ(result.termination, TerminationStatus::Infeasible);
    EXPECT_EQ(result.claim, Claim::Global);
    EXPECT_EQ(result.primal, ResultStatus::Infeasible);
    EXPECT_EQ(result.dual, ResultStatus::Certificate);
    EXPECT_EQ(check_of(result.report, biyos::stopping::kCertificate).verdict, Verdict::Passed);
}

}

TEST_F(PinnedTest, Maximum)
{
    const Result result = solve({.variables = pinned_at({2.0, -1.0}),
                                 .objective = separable({0.0, -3.0}, {1.0, 0.0}),
                                 .sense = ObjectiveSense::Maximize});
    expect_optimal(result, 7.0, -1.0);
    EXPECT_EQ(result.point.bounds, (Reals{-4.0, 3.0}));
}

TEST_F(PinnedTest, Saddle)
{
    expect_optimal(solve(sum({saddle(0.0, 0.0)})), 1.0);
    expect_proved(solve(sum({saddle(0.5, kInfinity)})));
    expect_proved(solve(sum({saddle(-kInfinity, -0.5)})));
}
