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

#include <algorithm>
#include <array>
#include <limits>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Deadline;
using biyos::kInfinity;
using biyos::kLargest;
using biyos::kTiniest;
using biyos::Model;
using biyos::Real;
using biyos::TerminationStatus;
using biyos::Variable;
using biyos::solver::Claimant;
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
using biyos::test::Row;
using biyos::test::variable;
using biyos::test::weighted;

using Reals = std::vector<Real>;

constexpr Real kAllowance = 1e-6;
constexpr Real kSkew = 1.0 + 1e-9;
constexpr Real kDrift = 0x1p-30;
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

Report claimed(Report report, const Model &model, Point &point)
{
    Harness harness(model);
    const Deadline deadline(harness.lookup, harness.env.clock(), harness.env.interrupt());
    const biyos::solver::Solved solved{.problem = harness.problem,
                                       .point = point,
                                       .objective = 0.0};
    Claimant claimant(harness.model,
                      harness.env.registry(),
                      harness.lookup,
                      deadline,
                      harness.timing);
    EXPECT_EQ(claimant.claim(report, solved), harness.problem.sense() * kNoBound);
    return report;
}

bool refuted(const Model &model, const Reals &rows)
{
    Harness harness(model);
    const Deadline deadline(harness.lookup, harness.env.clock(), harness.env.interrupt());
    const auto columns = biyos::to_size(model.n_variables());
    Point point{.x = Reals(columns), .rows = rows, .bounds = Reals(columns)};
    Claimant claimant(harness.model,
                      harness.env.registry(),
                      harness.lookup,
                      deadline,
                      harness.timing);
    return claimant.refutes({.problem = harness.problem, .point = point, .objective = 0.0});
}

Claim claim_at(const Model &model, const Reals &x, const Reals &rows)
{
    Point point{.x = x, .rows = rows, .bounds = Reals(x.size())};
    const Report report = claimed(detected(), model, point);
    EXPECT_EQ(report.status, TerminationStatus::Infeasible);
    return report.claim;
}

Claim claim_of(const Model &model, const Reals &rows)
{
    return claim_at(model, Reals(biyos::to_size(model.n_variables())), rows);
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

Row sided(Real sign, Real side)
{
    const Real infinite = sign * kInfinity;
    return {.function = weighted({1.0, 1.0}),
            .lower = (std::min)(sign * side, infinite),
            .upper = (std::max)(sign * side, infinite)};
}

Equilibrium opposites(Real sign, Real side)
{
    const Variable half = sign > 0.0 ? continuous(0.0, kInfinity) : continuous(-kInfinity, 0.0);
    return {.variables = {half, half}, .rows = {sided(-sign, -1.0), sided(sign, side)}};
}

Model opposed(Real sign, Real side)
{
    return model_of(opposites(sign, side));
}

Model paired(Real side)
{
    return model_of({
        .variables = {continuous(0.0, 1.0), continuous(0.0, 1.0)},
        .rows = {{.function = weighted({1.0, 0.0}), .lower = side}},
        .relations = {{.function = variable(0),
                       .lower = 0.0,
                       .upper = kInfinity,
                       .multiplier = variable(1)}},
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

TEST(RefuteTest, Asked)
{
    for (const Real size : kSizes)
    {
        EXPECT_TRUE(refuted(ledge(1.0 + 2.5 * kAllowance, 1.0), {size})) << size;
        EXPECT_FALSE(refuted(ledge(1.0 + 1.5 * kAllowance, 1.0), {size})) << size;
    }
    EXPECT_TRUE(refuted(opposed(1.0, 3.0), {-1.0, kSkew}));
    EXPECT_FALSE(refuted(paired(2.0), {1.0}));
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
    for (const Real multiplier : {0.0, -1.0, nan, kInfinity, -kInfinity, kLargest})
    {
        EXPECT_EQ(claim_of(ledge(2.0, 1.0), {multiplier}), Claim::Local) << multiplier;
    }
    EXPECT_EQ(claim_of(Model(), {}), Claim::Local);
    for (const Real odd : {0.0, nan, kInfinity, -kInfinity, kLargest, kTiniest})
    {
        EXPECT_EQ(claim_of(opposed(1.0, 3.0), {-1.0, odd}), Claim::Local) << odd;
        EXPECT_EQ(claim_of(opposed(1.0, 3.0), {odd, 1.0}), Claim::Local) << odd;
        EXPECT_EQ(claim_of(opposed(1.0, 3.0), {-odd, odd}), Claim::Local) << odd;
    }
}

TEST(RefuteTest, Settled)
{
    const Model model = ledge(2.0, 1.0);
    Point ray{.x = {0.0}, .rows = {1.0}, .bounds = {0.0}};
    Point none{.x = {0.0}, .rows = {0.0}, .bounds = {0.0}};
    Report proved = detected();
    proved.claim = Claim::Global;
    EXPECT_EQ(claimed(proved, model, none).claim, Claim::Global);
    proved.checks.push_back(found(Kind::Limit, Verdict::Passed));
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

TEST(RefuteTest, Corrected)
{
    for (const Real sign : {1.0, -1.0})
    {
        for (const Real size : kSizes)
        {
            SCOPED_TRACE(sign * size);
            const Real price = sign * size;
            for (const Reals &rows : {Reals{-price, price}, Reals{-price, price * kSkew}})
            {
                Point ray{.x = Reals(2), .rows = rows, .bounds = Reals(2)};
                const Report report = claimed(detected(), opposed(sign, 3.0), ray);
                EXPECT_EQ(report.status, TerminationStatus::Infeasible);
                EXPECT_EQ(report.claim, Claim::Global);
                EXPECT_LT(sign * ray.rows[0], -sign * ray.rows[1]);
                EXPECT_NEAR(ray.rows[0] / rows[0], 1.0, 1.0 - 1.0 / kSkew);
                EXPECT_NEAR(ray.rows[1] / rows[1], 1.0, 1.0 - 1.0 / kSkew);
                for (const Real slope : ray.bounds)
                {
                    EXPECT_EQ(slope, -(ray.rows[0] + ray.rows[1]));
                }
            }
        }
    }
}

TEST(RefuteTest, Repeated)
{
    const Variable half = continuous(0.0, kInfinity);
    const Model model = model_of({
        .variables = {half, half},
        .rows = {{.function = weighted({1.0, 0.0}), .lower = -kInfinity, .upper = 1.0},
                 {.function = weighted({1.0, -1.0}), .lower = 1.0},
                 {.function = weighted({0.0, 1.0}), .lower = 1.0}},
    });
    EXPECT_EQ(claim_of(model, {-1.0, 1.0 + kDrift, 1.0 + 0.875 * kDrift}), Claim::Global);
}

TEST(RefuteTest, Distant)
{
    const Model model = model_of({
        .variables = {continuous(0.0, kInfinity)},
        .rows = {{.function = variable(0), .lower = 1.0},
                 {.function = variable(0), .lower = -kInfinity, .upper = 0.0}},
    });
    EXPECT_EQ(claim_at(model, {2.0 / kDrift}, {1.0 + kDrift, -1.0}), Claim::Global);
}

TEST(RefuteTest, Uncorrected)
{
    for (const Real sign : {1.0, -1.0})
    {
        Equilibrium wide = opposites(sign, 3.0);
        wide.variables[1] = continuous(-kInfinity, kInfinity);
        for (const Model &model :
             {opposed(sign, 1.0 + 0.5 * kAllowance), opposed(sign, 0.5), model_of(wide)})
        {
            Point ray{.x = Reals(2), .rows = {-sign, sign}, .bounds = Reals(2)};
            EXPECT_EQ(claimed(detected(), model, ray).claim, Claim::Local);
            EXPECT_EQ(ray.rows, (Reals{-sign, sign}));
            EXPECT_EQ(ray.bounds, Reals(2));
        }
    }
}

TEST(RefuteTest, Relation)
{
    EXPECT_EQ(claim_of(paired(2.0), {1.0}), Claim::Global);
    EXPECT_EQ(claim_of(paired(0.5), {1.0}), Claim::Local);
}
