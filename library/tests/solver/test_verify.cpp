#include "adapted.hpp"
#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/convergence/complementarity.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "equilibrium.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/solve.hpp"
#include "lines.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "pinned.hpp"
#include "presolve/engine.hpp"
#include "presolve/reduction.hpp"
#include "solver/bricks.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/lagrangian.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/nlp/verify.hpp"
#include "solver/result.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Complement;
using biyos::Constraint;
using biyos::Env;
using biyos::Evaluation;
using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::LinearTerm;
using biyos::Lookup;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::Request;
using biyos::Stopping;
using biyos::TerminationStatus;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::ipm::Blocks;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Outcome;
using biyos::ipm::Recorder;
using biyos::ipm::Residuals;
using biyos::ipm::Values;
using biyos::presolve::Engine;
using biyos::presolve::Reduction;
using biyos::solver::Point;
using biyos::solver::nlp::Expansion;
using biyos::solver::nlp::Lagrangian;
using biyos::solver::nlp::Presolved;
using biyos::solver::nlp::Problem;
using biyos::solver::nlp::Recheck;
using biyos::solver::nlp::Trial;
using biyos::stopping::Check;
using biyos::stopping::check_of;
using biyos::stopping::Complementarity;
using biyos::stopping::final_slots_of;
using biyos::stopping::kComplementarity;
using biyos::stopping::kFeasibility;
using biyos::stopping::kGap;
using biyos::stopping::Kind;
using biyos::stopping::kMultiplierCap;
using biyos::stopping::kStationarity;
using biyos::stopping::kStrong;
using biyos::stopping::Misses;
using biyos::stopping::Policy;
using biyos::stopping::Report;
using biyos::stopping::Slot;
using biyos::stopping::slots_of;
using biyos::stopping::Verdict;
using biyos::test::continuous;
using biyos::test::model_of;
using biyos::test::paired;
using biyos::test::Polynomial;
using biyos::test::Row;
using biyos::test::shaped;
using biyos::test::sloped;

const std::vector<Real> kStart(4, 0.0);
const std::vector<Real> kOptimum{1.5, 0.0, 1.0, 0.5};
const std::vector<Real> kFarStart{0.0, 1.0};
constexpr Real kFar = 1e6;
constexpr Real kHuge = 1e14 + 3.0;
constexpr Real kResidual = 1e-9;
constexpr Real kShift = 1e-3;
constexpr Real kActive = 1.5;
constexpr Real kInside = 1e-3;
constexpr Real kMu = 1e-8;
constexpr Real kPenalty = 10.0;
constexpr Real kSlack = 2.0;
constexpr Real kPast = 2e-6;
constexpr std::array kBounds{0.0, 100.0};
constexpr std::array kPoles{-0.25, 0.0};

constexpr Real kPrice = 1e5;
constexpr Real kMissed = 5e-9;
const Point kShort{.x = {0.5, 0.5 - kMissed}, .rows = {kPrice}, .bounds = {0.0, 0.0}};
const Point kCrossed{.x = {1e16, 2.0 - kMissed, 1e16, -1.0},
                     .rows = {kPrice},
                     .bounds = {0.0, 0.0, 0.0, 0.0}};
const std::span<const Slot> kGapSlots = slots_of(Stopping::Gap);

struct Nearby
{
    Real lower;
    Real x;
    Real y;
};

constexpr std::array kNearby{Nearby{.lower = 100.0, .x = 100.0 + 5e-5, .y = 4e-5},
                             Nearby{.lower = kFar, .x = kFar + 0.5, .y = 0.4}};

Model priced(const Row &bounds)
{
    const Polynomial total{
        .linear = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}}};
    return model_of({.variables = {continuous(0.0, 1.0), continuous(0.0, 1.0)},
                     .objective = {.constant = -kPrice,
                                   .linear = {{.variable = 0, .coefficient = kPrice},
                                              {.variable = 1, .coefficient = kPrice}}},
                     .rows = {{.function = total, .lower = bounds.lower, .upper = bounds.upper}}});
}

Model leaned(const std::vector<Real> &slopes)
{
    Polynomial row;
    Polynomial objective{.constant = -kPrice};
    for (std::size_t j = 0; j < slopes.size(); ++j)
    {
        const Index variable = biyos::to_index(j);
        row.linear.push_back({.variable = variable, .coefficient = slopes[j]});
        objective.linear.push_back({.variable = variable, .coefficient = kPrice * slopes[j]});
    }
    return model_of({.variables = std::vector(slopes.size(), continuous(-kInfinity, kInfinity)),
                     .objective = objective,
                     .rows = {{.function = row, .lower = 1.0}}});
}

Point at(Real x, Real y, std::vector<Real> rows)
{
    return {.x = {x, y, x, y}, .rows = std::move(rows), .bounds = {0.0, 0.0, 0.0, 0.0}};
}

Point penalised()
{
    const Real q = kMu / (kPenalty * kSlack + 1.0);
    const Real lambda = kMu / kSlack - kPenalty * q;
    Point point = at(2.0 + lambda / 2.0, q, {lambda, 1.0});
    point.bounds[2] = kMu / kSlack;
    point.bounds[3] = kPenalty * kSlack + 1.0;
    return point;
}

Model preceded(Real centre)
{
    Model model = paired({.centre = centre});
    const Complement linked = model.complement(0);
    Complement pinned = linked;
    pinned.lower = 2.0;
    pinned.upper = 2.0;
    model.set_complements(std::array<Index, 1>{0}, std::array{pinned});
    model.add_complements(std::array{linked});
    return model;
}

struct Side
{
    Real lower = 0.0;
    Real upper = 0.0;
};

Model level(const std::vector<Real> &slopes, const Side &side, Real constant = 0.0)
{
    Model model;
    const Index count = biyos::to_index(slopes.size());
    model.add_variables(std::vector(slopes.size(), continuous(-kInfinity, kInfinity)));
    std::vector<LinearTerm> terms;
    for (Index variable = 0; variable < count; ++variable)
    {
        terms.push_back({.variable = variable, .coefficient = slopes[to_size(variable)]});
    }
    model.add_functions(std::array{constant}, std::array<Offset, 2>{0, count}, terms);
    model.add_constraints(
        std::array{Constraint{.function = 0, .lower = side.lower, .upper = side.upper}});
    return model;
}

void expect_verdicts(const Report &report, Verdict feasibility, Verdict complementarity)
{
    EXPECT_EQ(check_of(report, kFeasibility).verdict, feasibility);
    EXPECT_EQ(check_of(report, kStationarity).verdict, Verdict::Passed);
    EXPECT_EQ(check_of(report, kComplementarity).verdict, complementarity);
}

void expect_released(const Report &report)
{
    EXPECT_EQ(check_of(report, kFeasibility).verdict, Verdict::Passed);
    EXPECT_EQ(check_of(report, kComplementarity).value, 0.0);
    EXPECT_EQ(check_of(report, kStationarity).verdict, Verdict::Failed);
    EXPECT_GE(check_of(report, kStationarity).value, 1.0);
    EXPECT_EQ(report.claim, Claim::None);
}

int undefined(const Request &, std::span<Real> out, void *)
{
    std::ranges::fill(out, std::numeric_limits<Real>::quiet_NaN());
    return 0;
}

struct Solved
{
    Point point;
    Report engine;
};

struct Judge
{
    Judge(const Model &model, Env &env, const Lookup &lookup, std::span<const Slot> slots)
        : evaluation(model, env.stream(), env.pool()),
          problem(biyos::test::adapted(model, evaluation, lookup)),
          recheck(biyos::test::rechecked(model, problem, evaluation, lookup)),
          policy(env.registry(), lookup, slots)
    {
    }

    Evaluation evaluation;
    Problem problem;
    Recheck recheck;
    Policy policy;
};

class Harness : public testing::Test
{
  protected:
    Harness(Model built, std::vector<Real> first) : start(std::move(first)), model(std::move(built))
    {
    }

    void SetUp() override { biyos::solver::add_bricks(env.registry(), env.pool()); }

    Outcome run()
    {
        const biyos::Deadline deadline(lookup, env.clock(), env.interrupt());
        return biyos::ipm::solve(form,
                                 {.start = start},
                                 env.registry(),
                                 lookup,
                                 Stopping::Kkt,
                                 deadline,
                                 timing,
                                 nullptr);
    }

    Solved solve()
    {
        const Outcome outcome = run();
        return {.point = Expansion(form, presolved).point_of(outcome.iterate),
                .engine = outcome.report};
    }

    Report verify(const Point &point, Stopping preset = Stopping::Kkt)
    {
        Policy policy(env.registry(), lookup, preset);
        Recheck recheck = biyos::test::rechecked(model, problem, evaluation, lookup);
        return recheck.verify(point, Misses::Counted, policy, timing);
    }

    Report rechecked(const Model &other,
                     const Point &point,
                     std::span<const Slot> slots = slots_of(Stopping::Kkt))
    {
        Judge judge(other, env, lookup, slots);
        return judge.recheck.verify(point, Misses::Counted, judge.policy, timing);
    }

    std::optional<Trial> trial(const Model &other,
                               const Point &point,
                               Stopping preset = Stopping::Kkt)
    {
        Judge judge(other, env, lookup, slots_of(preset));
        return judge.recheck.trial(point, judge.policy, timing);
    }

    Real share(const Model &other, const Point &point)
    {
        Judge judge(other, env, lookup, slots_of(Stopping::Kkt));
        return judge.recheck.share(point);
    }

    Env env;
    Lookup lookup{env.options()};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    std::vector<Real> start;
    Model model;
    Evaluation evaluation{model, env.stream(), env.pool()};
    Problem problem = biyos::test::adapted(model, evaluation, lookup);
    Engine engine{env.registry(), lookup, {}};
    const Reduction reduction = biyos::test::reduction_of(model);
    Presolved presolved{problem, reduction, engine};
    Form form = Form::build(presolved, lookup, timing);
};

class VerifyTest : public Harness
{
  protected:
    VerifyTest() : Harness(biyos::test::quadratic(ObjectiveSense::Minimize), kStart) {}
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
    Lagrangian lagrangian(problem);
    const std::span<const Real> bounds = lagrangian.residual(kOptimum, rows);
    const Point point{.x = kOptimum, .rows = rows, .bounds = {bounds.begin(), bounds.end()}};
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

TEST_F(VerifyTest, MissedEquality)
{
    const Report report = rechecked(priced({.lower = 1.0, .upper = 1.0}), kShort, kGapSlots);
    EXPECT_EQ(check_of(report, kFeasibility).verdict, Verdict::Passed);
    EXPECT_EQ(check_of(report, kStationarity).verdict, Verdict::Passed);
    EXPECT_NEAR(check_of(report, kGap).value, kPrice * kMissed, 1e-9);
    EXPECT_EQ(check_of(report, kGap).verdict, Verdict::Failed);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(VerifyTest, MissedRow)
{
    const Report report = rechecked(priced({.lower = 1.0}), kShort, kGapSlots);
    EXPECT_EQ(check_of(report, kFeasibility).verdict, Verdict::Passed);
    EXPECT_NEAR(check_of(report, kGap).value, kPrice * kMissed, 1e-9);
    EXPECT_EQ(check_of(report, kGap).verdict, Verdict::Failed);
    EXPECT_NEAR(check_of(report, kComplementarity).value, kPrice * kMissed, 1e-9);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(VerifyTest, Repriced)
{
    const Point level{.x = {1e16, 1.0, 1e16}, .rows = {kPrice}, .bounds = {0.0, 0.0, 0.0}};
    const Report met = rechecked(leaned({1.0, 1.0, -1.0}), level, kGapSlots);
    EXPECT_EQ(check_of(met, kGap).value, 0.0);
    EXPECT_EQ(met.claim, Claim::Local);
    const Report missed = rechecked(leaned({1.0, 1.0, -1.0, 1.0}), kCrossed, kGapSlots);
    EXPECT_EQ(check_of(missed, kFeasibility).verdict, Verdict::Passed);
    EXPECT_NEAR(check_of(missed, kGap).value, kPrice * kMissed, 1e-9);
    EXPECT_EQ(missed.claim, Claim::None);
}

TEST_F(VerifyTest, Excused)
{
    const Model row = priced({.lower = 1.0});
    Judge judge(row, env, lookup, kGapSlots);
    const Report report = judge.recheck.verify(kShort, Misses::Excused, judge.policy, timing);
    EXPECT_EQ(check_of(report, kGap).value, 0.0);
    EXPECT_EQ(check_of(report, kComplementarity).value, 0.0);
    EXPECT_EQ(report.claim, Claim::Local);
}

TEST_F(VerifyTest, Rounded)
{
    constexpr Side kFloor{.lower = 0.0, .upper = kInfinity};
    constexpr Side kCeiling{.lower = -kInfinity, .upper = 0.0};
    for (const Real x : {kHuge, -kHuge})
    {
        const Real miss = std::fma(0.1, x, -0.1 * x);
        const Point point{.x = {x, 0.1 * x}, .rows = {0.0}, .bounds = {0.0, 0.0}};
        const Model rounded = level({0.1, -1.0}, miss > 0.0 ? kCeiling : kFloor);
        const Check feasibility = check_of(rechecked(rounded, point), kFeasibility);
        EXPECT_EQ(feasibility.verdict, Verdict::Failed);
        EXPECT_EQ(feasibility.value, std::abs(miss));
    }
}

TEST_F(VerifyTest, RoundedSquare)
{
    const Real x = 1e8 + 1.0;
    Model square = level({0.0, -1.0}, {});
    square.add_quadratic_terms(std::array<Index, 1>{0},
                               std::array<Offset, 2>{0, 1},
                               {{.row = 0, .column = 0, .coefficient = 1.0}});
    const Point point{.x = {x, x * x}, .rows = {0.0}, .bounds = {0.0, 0.0}};
    const Check feasibility = check_of(rechecked(square, point), kFeasibility);
    EXPECT_EQ(feasibility.verdict, Verdict::Failed);
    EXPECT_EQ(feasibility.value, 1.0);
}

TEST_F(VerifyTest, RoundedAway)
{
    const Point point{.x = {1e16, 1.0, 1e16}, .rows = {0.0}, .bounds = {0.0, 0.0, 0.0}};
    const Check feasibility =
        check_of(rechecked(level({1.0, 1.0, -1.0}, {.lower = 1.0, .upper = 1.0}), point),
                 kFeasibility);
    EXPECT_EQ(feasibility.verdict, Verdict::Passed);
    EXPECT_EQ(feasibility.value, 0.0);
}

TEST_F(VerifyTest, RoundedTiny)
{
    const Model shifted = level({1e17, 3.0, -1e17, 1.0}, {.lower = -kInfinity, .upper = 0.0});
    const Point point{.x = {1.0, 1.0, 1.0, 1e-300}, .rows = {0.0}, .bounds = {0.0, 0.0, 0.0, 0.0}};
    const Check feasibility = check_of(rechecked(shifted, point), kFeasibility);
    EXPECT_EQ(feasibility.verdict, Verdict::Failed);
    EXPECT_EQ(feasibility.value, 3.0);
}

TEST_F(VerifyTest, RoundedConstant)
{
    const Model moved = level({3.0, -1e17}, {.lower = -kInfinity, .upper = 0.0}, 1e17);
    const Point point{.x = {1.0, 1.0}, .rows = {0.0}, .bounds = {0.0, 0.0}};
    const Check feasibility = check_of(rechecked(moved, point), kFeasibility);
    EXPECT_EQ(feasibility.verdict, Verdict::Failed);
    EXPECT_EQ(feasibility.value, 3.0);
}

TEST_F(VerifyTest, Distant)
{
    const Model tied = level({0.1, -1.0}, {});
    Judge judge(tied, env, lookup, slots_of(Stopping::Kkt));
    for (const auto &[x, y] : {std::pair(1.0, 0.1), {kHuge, 0.1 * kHuge}, {1.0, 0.2}})
    {
        const Point point{.x = {x, y}, .rows = {0.0}, .bounds = {0.0, 0.0}};
        judge.recheck.verify(point, Misses::Counted, judge.policy, timing);
        EXPECT_EQ(judge.recheck.distant(), x > 1.0);
    }
}

TEST_F(VerifyTest, DistantEdge)
{
    const Model tied = level({1.0, -1.0}, {});
    Judge judge(tied, env, lookup, slots_of(Stopping::Kkt));
    const Real beyond = std::nextafter(Tolerances(lookup).allowance(0.0, {}), kInfinity);
    const Point point{.x = {beyond, 0.0}, .rows = {0.0}, .bounds = {0.0, 0.0}};
    const Report &report = judge.recheck.verify(point, Misses::Counted, judge.policy, timing);
    EXPECT_EQ(check_of(report, kFeasibility).verdict, Verdict::Failed);
    EXPECT_FALSE(judge.recheck.distant());
}

TEST_F(VerifyTest, DistantProduct)
{
    constexpr Side kFloor{.lower = 0.0, .upper = kInfinity};
    constexpr Side kTie{.lower = 0.0, .upper = 0.0};
    struct Case
    {
        Side side;
        Real x;
        Real multiplier;
        bool distant;
    };
    for (const auto &[side, x, multiplier, distant] :
         {Case{.side = kFloor, .x = 1e16 + 2.0, .multiplier = 1.0, .distant = true},
          Case{.side = kFloor, .x = 1e16 + 2.0, .multiplier = 0.0, .distant = false},
          Case{.side = kFloor, .x = 3e16, .multiplier = 1.0, .distant = false},
          Case{.side = kTie, .x = 1e16, .multiplier = 1.0, .distant = false}})
    {
        const Model apart = level({1.0, -1.0}, side);
        Judge judge(apart, env, lookup, slots_of(Stopping::Kkt));
        const Point point{.x = {x, 1e16}, .rows = {multiplier}, .bounds = {0.0, 0.0}};
        const Report &report = judge.recheck.verify(point, Misses::Counted, judge.policy, timing);
        EXPECT_EQ(check_of(report, kFeasibility).verdict, Verdict::Passed);
        EXPECT_EQ(judge.recheck.distant(), distant);
    }
}

TEST_F(VerifyTest, DistantGap)
{
    constexpr std::size_t kRows = 8;
    Model repeated = level({1.0, -1.0}, {.lower = 0.0, .upper = kInfinity});
    for (std::size_t i = 1; i < kRows; ++i)
    {
        repeated.add_constraints(
            std::array{Constraint{.function = 0, .lower = 0.0, .upper = kInfinity}});
    }
    Judge judge(repeated, env, lookup, slots_of(Stopping::Gap));
    Point point{.x = {1e16 + 2.0, 1e16}, .rows = std::vector(kRows, 0.0), .bounds = {0.0, 0.0}};
    const Report &accepted = judge.recheck.verify(point, Misses::Counted, judge.policy, timing);
    EXPECT_EQ(accepted.claim, Claim::Local);
    EXPECT_FALSE(judge.recheck.distant());
    const Real threshold = check_of(accepted, kComplementarity).threshold;
    std::ranges::fill(point.rows, 0.3 * threshold);
    const Report &refused = judge.recheck.verify(point, Misses::Counted, judge.policy, timing);
    EXPECT_EQ(check_of(refused, kComplementarity).verdict, Verdict::Passed);
    EXPECT_EQ(check_of(refused, kGap).verdict, Verdict::Failed);
    EXPECT_TRUE(judge.recheck.distant());
}

TEST_F(VerifyTest, DistantMiss)
{
    const Model crossed = leaned({1.0, 1.0, -1.0, 1.0});
    Judge judge(crossed, env, lookup, kGapSlots);
    const Report &report = judge.recheck.verify(kCrossed, Misses::Counted, judge.policy, timing);
    EXPECT_EQ(check_of(report, kGap).verdict, Verdict::Failed);
    EXPECT_FALSE(judge.recheck.distant());
}

TEST_F(VerifyTest, Gap)
{
    Point point = solve().point;
    point.bounds[3] = 1.0;
    const Report report = verify(point, Stopping::Gap);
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
    const Real one = check_of(verify(first, Stopping::Gap), kGap).value;
    const Real other = check_of(verify(second, Stopping::Gap), kGap).value;
    const Report report = verify(both, Stopping::Gap);
    EXPECT_GT((std::min)(one, other), 1e-3);
    EXPECT_NEAR(check_of(report, kGap).value, one + other, 1e-6);
    EXPECT_NEAR(check_of(report, kComplementarity).value, (std::max)(one, other), 1e-6);
}

TEST_F(VerifyTest, Bounds)
{
    Outcome outcome = run();
    Expansion expansion(form, presolved);
    const Real bound = expansion.point_of(outcome.iterate).bounds[1];
    for (Real &w : outcome.iterate.w)
    {
        w *= 2.0;
    }
    EXPECT_GT(bound, 1.0);
    EXPECT_DOUBLE_EQ(expansion.point_of(outcome.iterate).bounds[1], 2.0 * bound);
}

TEST_F(VerifyTest, Gradient)
{
    Lagrangian lagrangian(problem);
    lagrangian.residual(kStart, std::vector<Real>{1.0, 1.0});
    const std::span<const Real> gradient = lagrangian.gradient(kOptimum);
    std::vector<Real> expected(kOptimum.size());
    problem.gradient(kOptimum, expected);
    ASSERT_EQ(gradient.size(), expected.size());
    for (std::size_t j = 0; j < expected.size(); ++j)
    {
        EXPECT_DOUBLE_EQ(gradient[j], expected[j]) << j;
    }
}

TEST_F(VerifyTest, Stationary)
{
    const Report report = rechecked(paired({.centre = 0.0}), at(1.0, 0.0, {2.0, 1.0}));
    expect_verdicts(report, Verdict::Passed, Verdict::Failed);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(VerifyTest, Inner)
{
    expect_released(rechecked(paired({}), at(1.0, 0.0, {-2.0, 1.0})));
}

TEST_F(VerifyTest, Solution)
{
    for (const Real bound : kBounds)
    {
        const Model moved = paired({.lower = bound, .centre = bound + 2.0});
        const Report report = rechecked(moved, at(bound + 2.0, 0.0, {0.0, 1.0}));
        expect_verdicts(report, Verdict::Passed, Verdict::Passed);
        EXPECT_EQ(report.claim, Claim::Local);
    }
}

TEST_F(VerifyTest, Sign)
{
    for (const Real bound : kBounds)
    {
        const Model moved = paired({.slope = -1.0, .lower = bound, .centre = bound + 2.0});
        expect_released(rechecked(moved, at(bound, kPast, {-4.0, -1.0})));
    }
}

TEST_F(VerifyTest, Unbounded)
{
    for (const Nearby &nearby : kNearby)
    {
        const Model moved = paired({.slope = -1.0, .lower = nearby.lower, .centre = nearby.x});
        expect_released(rechecked(moved, at(nearby.x, nearby.y, {0.0, -1.0})));
    }
}

TEST_F(VerifyTest, Allowance)
{
    for (const Nearby &nearby : kNearby)
    {
        const Real centre = nearby.lower + 2.0;
        const Model moved = paired({.slope = 0.0, .lower = nearby.lower, .centre = centre});
        const Real lambda = 2.0 * (nearby.x - centre);
        const Report report = rechecked(moved, at(nearby.x, nearby.y, {lambda, 0.0}));
        expect_verdicts(report, Verdict::Passed, Verdict::Passed);
        EXPECT_EQ(report.claim, Claim::Local);
    }
}

TEST_F(VerifyTest, Remote)
{
    constexpr Real kRemote = 1e8;
    const Report report = rechecked(paired({.centre = kRemote}), at(kRemote, 50.0, {0.0, 1.0}));
    EXPECT_EQ(check_of(report, kFeasibility).verdict, Verdict::Failed);
    EXPECT_EQ(check_of(report, kFeasibility).value, 50.0);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(VerifyTest, Unlinked)
{
    const Model mixed = preceded(4.0);
    const Report wrong = rechecked(mixed, at(2.0, 0.0, {-5.0, 1.0, 1.0}));
    expect_verdicts(wrong, Verdict::Passed, Verdict::Failed);
    EXPECT_EQ(check_of(wrong, kComplementarity).value, 2.0);
    const Report right = rechecked(mixed, at(2.0, 0.0, {-4.0, 0.0, 1.0}));
    expect_verdicts(right, Verdict::Passed, Verdict::Passed);
}

TEST_F(VerifyTest, Pinned)
{
    const Report report = rechecked(preceded(4.0), at(3.0, 0.0, {-2.0, 0.0, 1.0}));
    EXPECT_EQ(check_of(report, kFeasibility).verdict, Verdict::Failed);
    EXPECT_EQ(check_of(report, kFeasibility).value, 1.0);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(VerifyTest, Penalty)
{
    const Report report = rechecked(paired({}), penalised());
    expect_verdicts(report, Verdict::Passed, Verdict::Passed);
    EXPECT_EQ(report.claim, Claim::Local);
}

TEST_F(VerifyTest, Left)
{
    const Report report = rechecked(paired({.slope = 0.0}), at(0.0, 1.0, {-4.0, 0.0}));
    expect_verdicts(report, Verdict::Passed, Verdict::Passed);
    EXPECT_EQ(report.claim, Claim::Local);
}

TEST_F(VerifyTest, Own)
{
    Model banded = paired({});
    const Point point = at(2.0, 1e-3, {0.0, 1.0});
    EXPECT_EQ(rechecked(banded, point).claim, Claim::None);
    banded.set_tolerances(Family::Complement,
                          std::array<Index, 1>{0},
                          std::array{1e-2},
                          std::array{0.0});
    expect_verdicts(rechecked(banded, point), Verdict::Passed, Verdict::Passed);
}

TEST_F(VerifyTest, Second)
{
    Model banded = preceded(2.0);
    const Point point = at(2.0, 1e-3, {0.0, 0.0, 1.0});
    EXPECT_EQ(rechecked(banded, point).claim, Claim::None);
    banded.set_tolerances(Family::Complement,
                          std::array<Index, 1>{1},
                          std::array{1e-2},
                          std::array{0.0});
    expect_verdicts(rechecked(banded, point), Verdict::Passed, Verdict::Passed);
}

TEST_F(VerifyTest, Mean)
{
    constexpr Real kBound = 1e4;
    Model bounded = paired({.slope = 2.0 * kBound});
    bounded.set_variables(std::array<Index, 1>{1}, std::array{continuous(0.0, kInfinity)});
    const Real x = 2.0 + 1.875e-5;
    Point point = at(x, 0.0, {2.0 * (x - 2.0), kBound});
    point.bounds[1] = kBound;
    const Report report = rechecked(bounded, point);
    EXPECT_EQ(check_of(report, kStationarity).verdict, Verdict::Passed);
    EXPECT_EQ(check_of(report, kComplementarity).verdict, Verdict::Failed);
    EXPECT_LT(check_of(report, kComplementarity).scale, kMultiplierCap);
}

TEST_F(VerifyTest, Lifted)
{
    Point point = at(2.0, 0.0, {0.0, 1.0});
    point.x[2] = 5.0;
    point.x[3] = 7.0;
    EXPECT_EQ(rechecked(paired({}), point).claim, Claim::Local);
}

TEST_F(VerifyTest, Apart)
{
    const Report report = rechecked(paired({}), at(1.0, 1.0, {-2.0, 1.0}));
    EXPECT_EQ(check_of(report, kFeasibility).verdict, Verdict::Failed);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(VerifyTest, Strong)
{
    const Model complemented = paired({});
    const Point corner = at(0.0, 0.0, {-4.0, 1.0});
    const Report accepted = rechecked(complemented, corner);
    expect_verdicts(accepted, Verdict::Passed, Verdict::Passed);
    EXPECT_EQ(accepted.claim, Claim::Local);
    const Report report = rechecked(complemented, corner, final_slots_of(Stopping::Kkt));
    expect_verdicts(report, Verdict::Passed, Verdict::Passed);
    EXPECT_EQ(report.status, TerminationStatus::NotSolved);
    EXPECT_EQ(report.claim, Claim::None);
    EXPECT_EQ(check_of(report, kStrong).verdict, Verdict::Failed);
    EXPECT_EQ(check_of(report, kStrong).value, 4.0);
    const Point solution = at(2.0, 0.0, {0.0, 1.0});
    EXPECT_EQ(rechecked(complemented, solution, final_slots_of(Stopping::Kkt)).claim, Claim::Local);
}

TEST_F(VerifyTest, Beside)
{
    const std::span<const Slot> slots = final_slots_of(Stopping::Kkt);
    const Report left = rechecked(paired({.slope = 0.4}), at(0.0, kPast, {-4.0, 0.4}), slots);
    expect_verdicts(left, Verdict::Passed, Verdict::Passed);
    EXPECT_EQ(check_of(left, kStrong).value, 0.4);
    EXPECT_EQ(left.claim, Claim::None);
    const Real lambda = 2.0 * (kPast + 0.2);
    const Model rewarded = paired({.slope = -1.0, .centre = -0.2});
    const Report middle = rechecked(rewarded, at(kPast, 0.0, {lambda, -1.0}), slots);
    expect_verdicts(middle, Verdict::Passed, Verdict::Passed);
    EXPECT_EQ(check_of(middle, kStrong).value, lambda);
    EXPECT_EQ(middle.claim, Claim::None);
}

TEST_F(VerifyTest, Branch)
{
    const std::span<const Slot> slots = final_slots_of(Stopping::Kkt);
    const Report apart = rechecked(paired({.slope = 0.0}), at(0.0, 1.0, {-4.0, 0.0}), slots);
    EXPECT_EQ(apart.claim, Claim::Local);
    const Model pressed = paired({.slope = 0.4, .centre = -1.0});
    const Report near = rechecked(pressed, at(0.0, kPast, {2.0, 0.4}), slots);
    EXPECT_EQ(check_of(near, kStrong).value, 0.0);
    EXPECT_EQ(near.claim, Claim::Local);
}

TEST_F(VerifyTest, Linked)
{
    const Point corner = at(2.0, 0.0, {0.0, 4.0, -4.0});
    const Report report = rechecked(preceded(0.0), corner, final_slots_of(Stopping::Kkt));
    EXPECT_EQ(check_of(report, kStrong).value, 4.0);
}

TEST_F(VerifyTest, Twice)
{
    Model twice = paired({});
    twice.add_complements(std::array{twice.complement(0)});
    const std::vector<Real> zeros(6, 0.0);
    const std::array rows{std::vector<Real>{-4.0, 0.0, 0.5, 0.5},
                          std::vector<Real>{0.5, 0.5, -4.0, 0.0}};
    for (const std::vector<Real> &multipliers : rows)
    {
        const Point corner{.x = zeros, .rows = multipliers, .bounds = zeros};
        const Report report = rechecked(twice, corner, final_slots_of(Stopping::Kkt));
        EXPECT_EQ(check_of(report, kStrong).value, 4.0);
    }
}

TEST_F(VerifyTest, Feasibility)
{
    constexpr Real kUpper = 1e12;
    constexpr Real kCrossing = 100.0;
    constexpr Real kFree = -kUpper - kCrossing + 1.0;
    const Model joined = biyos::test::joined(kUpper);
    const auto judged = [&](Real x, Stopping preset)
    {
        const Point point{.x = {x, kFree}, .rows = {0.0}, .bounds = {9.0, 9.0}};
        return trial(joined, point, preset).value().feasibility;
    };
    for (const Stopping preset : {Stopping::Kkt, Stopping::Gap})
    {
        EXPECT_EQ(judged(kUpper + kCrossing, preset), Verdict::Passed);
        EXPECT_EQ(judged(kUpper, preset), Verdict::Failed);
        EXPECT_EQ(judged(2.0 * kUpper, preset), Verdict::Failed);
    }
}

TEST_F(VerifyTest, Complements)
{
    const Model linked = paired({});
    EXPECT_EQ(trial(linked, at(2.0, 0.0, {0.0, 0.0})).value().feasibility, Verdict::Passed);
    EXPECT_EQ(trial(linked, at(1.0, 1.0, {0.0, 0.0})).value().feasibility, Verdict::Failed);
}

TEST_F(VerifyTest, Share)
{
    const Model linked = paired({});
    EXPECT_EQ(share(linked, at(2.0, 0.0, {0.0, 0.0})), 0.0);
    EXPECT_EQ(share(linked, at(1.0, 1.0, {0.0, 0.0})), 1.0 / Tolerances(lookup).allowance(0.0, {}));
}

TEST_F(VerifyTest, Unused)
{
    Model loose = paired({});
    const Index unused = loose.n_functions();
    loose.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
    const Index callback = loose.add_callback(std::array{unused}, nullptr);
    loose.set_callback_function(callback, undefined);
    EXPECT_EQ(trial(loose, at(2.0, 0.0, {0.0, 0.0})).value().feasibility, Verdict::Passed);
}

TEST_F(VerifyTest, Free)
{
    for (const Real x : kPoles)
    {
        SCOPED_TRACE(x);
        const std::optional<Trial> free =
            trial(shaped(BIYOS_OP_LOG, x, kInfinity), {.x = {x}, .rows = {0.0}, .bounds = {1.0}});
        ASSERT_TRUE(free.has_value());
        EXPECT_EQ(free->feasibility, Verdict::Passed);
        EXPECT_EQ(free->objective, x);
    }
}

TEST_F(VerifyTest, FreeSlope)
{
    for (const Real x : kPoles)
    {
        SCOPED_TRACE(x);
        const Report report = rechecked(shaped(BIYOS_OP_SQRT, x, kInfinity),
                                        {.x = {x}, .rows = {0.0}, .bounds = {1.0}},
                                        final_slots_of(Stopping::Kkt));
        EXPECT_EQ(check_of(report, kStationarity).value, 0.0);
        EXPECT_EQ(report.claim, Claim::Local);
    }
}

TEST_F(VerifyTest, Undefined)
{
    for (const Real x : kPoles)
    {
        SCOPED_TRACE(x);
        const Point point{.x = {x}, .rows = {0.0}, .bounds = {1.0}};
        EXPECT_FALSE(trial(shaped(BIYOS_OP_LOG, x, 1.0), point).has_value());
        EXPECT_FALSE(trial(sloped(BIYOS_OP_LOG, x), point).has_value());
    }
}

TEST_F(VerifyTest, UndefinedPair)
{
    Model linked = paired({});
    const std::array x{linked.add_variable_node(0)};
    const std::array log{linked.add_node(BIYOS_OP_LOG, x, {})};
    linked.attach_expressions(std::array<Index, 1>{0}, log);
    EXPECT_EQ(trial(linked, at(1.0, 0.0, {0.0, 0.0})).value().feasibility, Verdict::Passed);
    for (const Real pole : kPoles)
    {
        SCOPED_TRACE(pole);
        EXPECT_FALSE(trial(linked, at(pole, 0.0, {0.0, 0.0})).has_value());
        EXPECT_FALSE(trial(linked, at(pole, 1.0, {0.0, 0.0})).has_value());
    }
}

TEST_F(VerifyTest, Cut)
{
    Point point = penalised();
    const Point lifted = point;
    biyos::solver::nlp::cut(point, {.variables = 2, .rows = 0});
    EXPECT_EQ(point.x, (std::vector<Real>{lifted.x[0], lifted.x[1]}));
    EXPECT_EQ(point.bounds, (std::vector<Real>{0.0, 0.0}));
    EXPECT_TRUE(point.rows.empty());
}

class SlackTest : public Harness
{
  protected:
    SlackTest() : Harness(biyos::test::far_row(kFar), kFarStart) {}

    Point point_of(Real lambda, Real w)
    {
        Outcome outcome = run();
        EXPECT_EQ(outcome.report.claim, Claim::Local);
        outcome.iterate.lambda[0] += lambda;
        outcome.iterate.w[0] += w;
        return Expansion(form, presolved).point_of(outcome.iterate);
    }

    Report shifted(Real lambda, Real w) { return verify(point_of(lambda, w)); }
};

TEST_F(SlackTest, FarBound)
{
    const Report report = shifted(-kResidual, 0.0);
    EXPECT_EQ(check_of(report, kComplementarity).verdict, Verdict::Passed);
    EXPECT_EQ(report.claim, Claim::Local);
}

TEST_F(SlackTest, Residual)
{
    const Report report = shifted(0.0, kShift);
    EXPECT_EQ(check_of(report, kStationarity).verdict, Verdict::Failed);
    EXPECT_EQ(report.claim, Claim::None);
}

TEST_F(SlackTest, Pinned)
{
    const Point point = point_of(0.0, kShift);
    Lagrangian lagrangian(problem);
    EXPECT_DOUBLE_EQ(point.bounds[1], lagrangian.residual(point.x, point.rows)[1]);
}

class ChargeTest : public Harness
{
  protected:
    ChargeTest() : Harness(biyos::test::far_row(kActive), kFarStart) {}

    Check measured(const Iterate &iterate)
    {
        const Blocks blocks(form);
        Values values = form.values();
        form.evaluate(iterate.x, values, timing);
        Residuals residuals(form.counts(), blocks.size());
        biyos::ipm::measure(form, blocks, values, iterate, 0.0, residuals, timing);
        Recorder recorder(form, blocks, Tolerances(lookup));
        return Complementarity(lookup).check(recorder.record(values, iterate, residuals, timing));
    }
};

TEST_F(ChargeTest, Drift)
{
    Outcome outcome = run();
    Iterate &iterate = outcome.iterate;
    iterate.x[0] -= kInside;
    iterate.s[0] = (kActive + form.relaxed().s.upper[0]) / 2.0;
    const Point point = Expansion(form, presolved).point_of(iterate);
    EXPECT_EQ(outcome.report.claim, Claim::Local);
    EXPECT_GT(iterate.s[0], kActive);
    std::vector<Real> rows(1);
    problem.rows(point.x, rows);
    EXPECT_LT(rows[0], kActive);
    EXPECT_EQ(measured(iterate).verdict, Verdict::Failed);
    EXPECT_EQ(check_of(verify(point), kComplementarity).verdict, Verdict::Failed);
}

}
