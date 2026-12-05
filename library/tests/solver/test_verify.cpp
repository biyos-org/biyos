#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "solver/bricks.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/problem.hpp"
#include "solver/nlp/verify.hpp"
#include "solver/result.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Claim;
using biyos::Env;
using biyos::Evaluation;
using biyos::Lookup;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::solver::Point;
using biyos::solver::nlp::Problem;
using biyos::stopping::Check;
using biyos::stopping::check_of;
using biyos::stopping::Kind;
using biyos::stopping::Report;
using biyos::stopping::Verdict;

const std::vector<Real> kStart(4, 0.0);

struct Solved
{
    Point point;
    Report engine;
};

class VerifyTest : public testing::Test
{
  protected:
    void SetUp() override { biyos::solver::add_bricks(env.registry(), env.pool()); }

    Solved solve()
    {
        biyos::ipm::Form form = biyos::ipm::Form::build(problem, lookup, timing);
        const biyos::Deadline deadline(lookup, env.clock(), env.interrupt());
        const biyos::ipm::Outcome outcome =
            biyos::ipm::solve(form, kStart, env.registry(), lookup, deadline, timing);
        return {.point = biyos::solver::nlp::point_of(form, problem, outcome.iterate),
                .engine = outcome.report};
    }

    Report verify(const Point &point)
    {
        biyos::stopping::Policy policy(env.registry(), lookup);
        return biyos::solver::nlp::verify(problem, point, policy, timing);
    }

    Env env;
    Lookup lookup{env.options()};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Model model = biyos::test::quadratic(ObjectiveSense::Minimize);
    Evaluation evaluation{model, env.stream(), env.pool()};
    Problem problem{model, evaluation, lookup};
};

TEST_F(VerifyTest, Agrees)
{
    const Solved solved = solve();
    const Report report = verify(solved.point);
    EXPECT_EQ(solved.engine.claim, Claim::Local);
    EXPECT_EQ(report.claim, Claim::Local);
    for (const Check &check : solved.engine.checks)
    {
        if (check.kind == Kind::Convergence)
        {
            EXPECT_EQ(check_of(report, check.name).verdict, check.verdict) << check.name;
        }
    }
}

TEST_F(VerifyTest, PastBound)
{
    Point point = solve().point;
    point.x[1] = -1e-3;
    const Report report = verify(point);
    EXPECT_EQ(check_of(report, biyos::stopping::kFeasibility).verdict, Verdict::Failed);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(VerifyTest, WrongSign)
{
    Point point = solve().point;
    point.bounds[1] = -point.bounds[1];
    const Report report = verify(point);
    EXPECT_EQ(check_of(report, biyos::stopping::kStationarity).verdict, Verdict::Failed);
    EXPECT_EQ(report.claim, Claim::None);
}

}
