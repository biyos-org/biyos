#include "bound.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "equilibrium.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "pinned.hpp"
#include "solver/claim.hpp"
#include "solver/result.hpp"

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Deadline;
using biyos::kInfinity;
using biyos::Model;
using biyos::Real;
using biyos::TerminationStatus;
using biyos::solver::kNoBound;
using biyos::solver::Point;
using biyos::stopping::Check;
using biyos::stopping::Kind;
using biyos::stopping::Report;
using biyos::stopping::unchecked;
using biyos::stopping::Verdict;
using biyos::test::continuous;
using biyos::test::Equilibrium;
using biyos::test::Harness;
using biyos::test::ledge;
using biyos::test::model_of;
using biyos::test::variable;
using biyos::test::weighted;

using Reals = std::vector<Real>;

constexpr Real kAllowance = 1e-6;
constexpr std::array kSizes{1e-100, 1e-6, 1.0, 1e6, 1e100};

Check found(Kind kind, Verdict verdict)
{
    Check check = unchecked(kind);
    check.verdict = verdict;
    return check;
}

Report detected()
{
    return {.status = TerminationStatus::Infeasible,
            .claim = Claim::Local,
            .checks = {found(Kind::Convergence, Verdict::Failed),
                       found(Kind::Detection, Verdict::Passed)}};
}

Report claimed(Report report, const Model &model, const Point &point)
{
    Harness harness(model);
    const Deadline deadline(harness.lookup, harness.env.clock(), harness.env.interrupt());
    const biyos::solver::Solved solved{.model = harness.model,
                                       .problem = harness.problem,
                                       .point = point,
                                       .objective = 0.0};
    const Real bound = biyos::solver::claim(report,
                                            solved,
                                            harness.env.registry(),
                                            harness.lookup,
                                            deadline,
                                            harness.timing);
    EXPECT_EQ(bound, harness.problem.sense() * kNoBound);
    return report;
}

Claim claim_of(const Model &model, const Reals &rows)
{
    const auto columns = biyos::to_size(model.n_variables());
    const Point point{.x = Reals(columns), .rows = rows, .bounds = Reals(columns)};
    const Report report = claimed(detected(), model, point);
    EXPECT_EQ(report.status, TerminationStatus::Infeasible);
    return report.claim;
}

Model faint(Real side, Real lower, Real upper)
{
    return model_of({
        .variables = {continuous(lower, upper), continuous(-kInfinity, 5.5)},
        .objective = weighted({1.0, -1.0}),
        .rows = {{.function = weighted({1e-150, 0.0}), .lower = side, .upper = side},
                 {.function = weighted({0.0, 0.5}), .lower = 2.75, .upper = 2.75}},
    });
}

}

TEST(RefuteTest, Proved)
{
    for (const Real size : kSizes)
    {
        EXPECT_EQ(claim_of(ledge(2.0, 1.0), {size}), Claim::Global) << size;
        EXPECT_EQ(claim_of(ledge(0.5, 1.0), {size}), Claim::Local) << size;
    }
}

TEST(RefuteTest, Allowance)
{
    for (const Real size : kSizes)
    {
        EXPECT_EQ(claim_of(ledge(1.0 + 1.5 * kAllowance, 1.0), {size}), Claim::Local) << size;
        EXPECT_EQ(claim_of(ledge(1.0 + 2.5 * kAllowance, 1.0), {size}), Claim::Global) << size;
    }
}

TEST(RefuteTest, Open)
{
    EXPECT_EQ(claim_of(faint(0.5, -kInfinity, kInfinity), {1.0, 0.0}), Claim::Local);
    EXPECT_EQ(claim_of(faint(0.5, 0.0, kInfinity), {1.0, 0.0}), Claim::Local);
    EXPECT_EQ(claim_of(faint(0.5, -kInfinity, 0.0), {1.0, 0.0}), Claim::Global);
    EXPECT_EQ(claim_of(faint(-15.0, -kInfinity, kInfinity), {-1.0, 0.0}), Claim::Local);
    EXPECT_EQ(claim_of(faint(-15.0, -kInfinity, 0.0), {-1.0, 0.0}), Claim::Local);
    EXPECT_EQ(claim_of(faint(-15.0, 0.0, kInfinity), {-1.0, 0.0}), Claim::Global);
}

TEST(RefuteTest, Extreme)
{
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    const Real largest = (std::numeric_limits<Real>::max)();
    for (const Real multiplier : {0.0, -1.0, nan, kInfinity, -kInfinity, largest})
    {
        EXPECT_EQ(claim_of(ledge(2.0, 1.0), {multiplier}), Claim::Local) << multiplier;
    }
    EXPECT_EQ(claim_of(Model(), {}), Claim::Local);
}

TEST(RefuteTest, Settled)
{
    const Model model = ledge(2.0, 1.0);
    const Point ray{.x = {0.0}, .rows = {1.0}, .bounds = {0.0}};
    const Point none{.x = {0.0}, .rows = {0.0}, .bounds = {0.0}};
    Report proved = detected();
    proved.claim = Claim::Global;
    EXPECT_EQ(claimed(proved, model, none).claim, Claim::Global);
    for (const TerminationStatus status :
         {TerminationStatus::LocallyInfeasible, TerminationStatus::IterationLimit})
    {
        Report report = detected();
        report.status = status;
        report.checks.back().verdict = Verdict::Failed;
        const Report settled = claimed(report, model, ray);
        EXPECT_EQ(settled.status, status);
        EXPECT_EQ(settled.claim, Claim::Local);
    }
}

TEST(RefuteTest, Relation)
{
    Equilibrium problem{
        .variables = {continuous(0.0, 1.0), continuous(0.0, 1.0)},
        .rows = {{.function = weighted({1.0, 0.0}), .lower = 2.0}},
        .relations = {{.function = variable(0),
                       .lower = 0.0,
                       .upper = kInfinity,
                       .multiplier = variable(1)}},
    };
    EXPECT_EQ(claim_of(model_of(problem), {1.0}), Claim::Global);
    problem.rows.front().lower = 0.5;
    EXPECT_EQ(claim_of(model_of(problem), {1.0}), Claim::Local);
}
