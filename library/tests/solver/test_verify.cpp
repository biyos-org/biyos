#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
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

#include <algorithm>
#include <cmath>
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
using biyos::Stopping;
using biyos::Timing;
using biyos::TimingTree;
using biyos::solver::Point;
using biyos::solver::nlp::Problem;
using biyos::stopping::Check;
using biyos::stopping::check_of;
using biyos::stopping::kComplementarity;
using biyos::stopping::kGap;
using biyos::stopping::Kind;
using biyos::stopping::kMultiplierCap;
using biyos::stopping::kStationarity;
using biyos::stopping::Report;
using biyos::stopping::Verdict;

const std::vector<Real> kStart(4, 0.0);
const std::vector<Real> kOptimum{1.5, 0.0, 1.0, 0.5};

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
        const biyos::ipm::Outcome outcome = biyos::ipm::solve(form,
                                                              kStart,
                                                              env.registry(),
                                                              lookup,
                                                              Stopping::Nonconvex,
                                                              deadline,
                                                              timing);
        return {.point = biyos::solver::nlp::point_of(form, problem, outcome.iterate),
                .engine = outcome.report};
    }

    Report verify(const Point &point, Stopping preset = Stopping::Nonconvex)
    {
        biyos::stopping::Policy policy(env.registry(), lookup, preset);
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

TEST_F(VerifyTest, Inactive)
{
    Point point = solve().point;
    point.bounds[3] = 1.0;
    const Report report = verify(point);
    EXPECT_EQ(check_of(report, kComplementarity).verdict, Verdict::Failed);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(VerifyTest, WrongSide)
{
    Point point = solve().point;
    point.bounds[0] = 1e-2;
    const Report report = verify(point);
    EXPECT_EQ(check_of(report, kComplementarity).verdict, Verdict::Failed);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(VerifyTest, Scale)
{
    const std::vector<Real> rows{-3e3, 6e3};
    const Point point{.x = kOptimum,
                      .rows = rows,
                      .bounds = biyos::solver::nlp::lagrangian(problem, kOptimum, rows)};
    const Real total = std::abs(rows[0]) + 2.0 * std::abs(rows[1]) + std::abs(point.bounds[1]) +
                       std::abs(point.bounds[2]) + std::abs(point.bounds[3]);
    const Report report = verify(point);
    EXPECT_DOUBLE_EQ(check_of(report, kStationarity).scale, total / 6.0 / kMultiplierCap);
}

TEST_F(VerifyTest, Equality)
{
    const Point point{.x = {1.5 + 1e-7, 0.0, 1.0, 0.5},
                      .rows = {1e3, 1.5},
                      .bounds = {0.0, 2.0, 1.5, 0.0}};
    const Report report = verify(point);
    EXPECT_EQ(check_of(report, biyos::stopping::kFeasibility).verdict, Verdict::Passed);
    EXPECT_EQ(check_of(report, kComplementarity).verdict, Verdict::Passed);
}

TEST_F(VerifyTest, Gap)
{
    Point point = solve().point;
    point.bounds[3] = 1.0;
    const Report report = verify(point, Stopping::Linear);
    const Check &gap = check_of(report, kGap);
    const Check &complementarity = check_of(report, kComplementarity);
    EXPECT_EQ(gap.verdict, Verdict::Failed);
    EXPECT_GE(gap.value, complementarity.value);
    EXPECT_NEAR(gap.value, complementarity.value, 1e-6);
    EXPECT_EQ(gap.scale, (std::max)(1.0, std::abs(problem.objective(point.x))));
}

TEST_F(VerifyTest, Sum)
{
    const Point solved = solve().point;
    Point first = solved;
    first.bounds[3] = 1.0;
    Point second = solved;
    second.bounds[0] = 1e-2;
    Point both = first;
    both.bounds[0] = 1e-2;
    const Real one = check_of(verify(first, Stopping::Linear), kGap).value;
    const Real other = check_of(verify(second, Stopping::Linear), kGap).value;
    const Report report = verify(both, Stopping::Linear);
    EXPECT_GT((std::min)(one, other), 1e-3);
    EXPECT_NEAR(check_of(report, kGap).value, one + other, 1e-6);
    EXPECT_NEAR(check_of(report, kComplementarity).value, (std::max)(one, other), 1e-6);
}

}
