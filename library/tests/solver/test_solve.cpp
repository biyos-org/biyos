#include "biyos/biyos.h"
#include "contract.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "environment.hpp"
#include "ipm/bricks.hpp"
#include "linalg/bricks.hpp"
#include "linalg/factor/factor.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "presolve/bricks.hpp"
#include "refusal.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <numeric>
#include <set>
#include <string>
#include <string_view>
#include <utility>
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
using biyos::Family;
using biyos::Field;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Option;
using biyos::Real;
using biyos::ResultStatus;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::Tolerances;
using biyos::linalg::LinearSolver;
using biyos::solver::Result;
using biyos::stopping::Check;
using biyos::stopping::check_of;
using biyos::stopping::Kind;
using biyos::stopping::Record;
using biyos::stopping::StoppingTest;
using biyos::stopping::Verdict;
using biyos::test::add_objective;
using biyos::test::failure;
using biyos::test::kEdge;
using biyos::test::kSteep;
using biyos::test::linalg_env;
using biyos::test::overflowing;
using biyos::test::punctured;
using biyos::test::registered;

using Reals = std::vector<Real>;

constexpr Real kNear = 1e-5;
constexpr Real kFar = -3.0;
constexpr Real kCrossing = 1e-8;
constexpr std::array kUndefined{0, 1};
constexpr std::string_view kClaim = "solver/claim";
constexpr std::string_view kBound = "solver/bound";
constexpr Real kLoose = 1e-6;
constexpr Real kCoarse = 1e-3;
constexpr std::string_view kDiagonal = "normal needs a diagonal Hessian";
constexpr std::array kPresets{BIYOS_STOP_AUTO, BIYOS_STOP_KKT, BIYOS_STOP_GAP};
constexpr std::string_view kRefusedFeasibility =
    "solver: the recheck refuses the point on feasibility";
constexpr std::string_view kRefusedComplementarity =
    "solver: the recheck refuses the point on complementarity";

constexpr std::array<std::string_view, 6> kNames{biyos::stopping::kFeasibility,
                                                 biyos::stopping::kStationarity,
                                                 biyos::stopping::kComplementarity,
                                                 biyos::stopping::kCertificate,
                                                 "iterations",
                                                 "deadline"};

struct Ending
{
    TerminationStatus status;
    Claim claim;
};

constexpr Ending kLocal{.status = TerminationStatus::LocallySolved, .claim = Claim::Local};
constexpr Ending kGlobal{.status = TerminationStatus::Optimal, .claim = Claim::Global};

struct Known
{
    Model model;
    Real optimum;
};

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

std::vector<Index> indices_of(const Reals &values)
{
    std::vector<Index> indices(values.size());
    std::iota(indices.begin(), indices.end(), Index{0});
    return indices;
}

void expect_converged(const Result &result)
{
    EXPECT_EQ(result.primal, ResultStatus::Feasible);
    EXPECT_EQ(result.dual, ResultStatus::Feasible);
    for (const Check &check : result.report.checks)
    {
        if (check.kind == Kind::Convergence)
        {
            EXPECT_EQ(check.verdict, Verdict::Passed) << check.name;
        }
    }
}

void expect_reached(const Result &result, Real optimum, const Tolerances &tolerances)
{
    EXPECT_EQ(result.termination == TerminationStatus::Optimal, result.claim == Claim::Global);
    if (result.claim == Claim::Global)
    {
        ASSERT_TRUE(std::isfinite(optimum));
        const Real scale = (std::max)(1.0, std::abs(optimum));
        const Real distance = std::abs(result.objective - optimum);
        EXPECT_LE(distance, biyos::stopping::threshold_of(scale, tolerances.gap()));
    }
}

void expect_solved(const Result &result, const Ending &ending)
{
    EXPECT_EQ(result.termination, ending.status);
    EXPECT_EQ(result.report.status, ending.status);
    EXPECT_EQ(result.claim, ending.claim);
    EXPECT_EQ(result.report.claim, ending.claim);
    expect_converged(result);
}

void expect_result(const Result &result, const Expected &expected, const Ending &ending)
{
    expect_solved(result, ending);
    expect_near(result.point.x, expected.x, "x");
    expect_near(result.point.rows, expected.rows, "row");
    expect_near(result.point.bounds, expected.bounds, "bound");
    EXPECT_NEAR(result.objective, expected.objective, kNear);
}

struct Setting
{
    std::string solver;
    std::string kkt;
};

std::vector<Setting> settings()
{
    std::vector<Setting> settings;
    for (const std::string &solver : registered<LinearSolver, linalg_env>())
    {
        for (const std::string kkt : {"augmented", "normal"})
        {
            settings.push_back({.solver = solver, .kkt = kkt});
        }
    }
    return settings;
}

std::string setting_name(const testing::TestParamInfo<Setting> &info)
{
    return info.param.solver + "_" + info.param.kkt;
}

bool diagonal_only(const Setting &setting)
{
    return setting.kkt == "normal";
}

void expect_refuted(const Result &result)
{
    EXPECT_EQ(result.termination, TerminationStatus::Infeasible);
    EXPECT_EQ(result.claim, Claim::Global);
    EXPECT_EQ(result.primal, ResultStatus::Infeasible);
    EXPECT_EQ(result.dual, ResultStatus::Certificate);
    EXPECT_EQ(check_of(result.report, biyos::stopping::kCertificate).verdict, Verdict::Passed);
}

void expect_ray(const Model &model, const Result &result, Real tolerance)
{
    ASSERT_EQ(result.point.rows.size(), 1U);
    ASSERT_EQ(result.point.bounds.size(), 1U);
    const Real row = result.point.rows[0];
    const Real bound = result.point.bounds[0];
    const Real size = (std::max)(std::abs(row), std::abs(bound));
    EXPECT_GT(row, 0.0);
    EXPECT_LT(bound, 0.0);
    EXPECT_LE(std::abs(row + bound), tolerance * size);
    const Real support = row * model.constraint(0).lower + bound * model.variable(0).upper;
    EXPECT_GT(support, 0.0);
}

bool opening(const Field &field)
{
    return field.name == "edge" && field.value == "begin";
}

bool begins(const Event &event)
{
    return std::ranges::any_of(event.fields, opening);
}

bool gap(const Check &check)
{
    return check.name == biyos::stopping::kGap;
}

Reals rising(Index count)
{
    Reals costs;
    for (Index j = 0; j < count; ++j)
    {
        costs.push_back(0.1 + static_cast<Real>(j) / static_cast<Real>(count));
    }
    return costs;
}

Reals positive(Reals x)
{
    for (Real &value : x)
    {
        value = (std::max)(value, 0.0);
    }
    return x;
}

Real cost_of(const Reals &costs, const Reals &x)
{
    return std::inner_product(costs.begin(), costs.end(), x.begin(), 0.0);
}

Model capped(int *status, Real upper)
{
    Model model = punctured(status);
    model.add_constraints(
        std::array{Constraint{.function = 0, .lower = -kInfinity, .upper = upper}});
    return model;
}

Expected quadratic_optimum(Real objective)
{
    return {.x = {1.5, 0.0, 1.0, 0.5},
            .rows = {-1.5, 1.5},
            .bounds = {0.0, 2.0, 1.5, 0.0},
            .objective = objective};
}

class Rejecting final : public StoppingTest
{
  public:
    Rejecting(std::unique_ptr<StoppingTest> test, bool rejected)
        : test_(std::move(test)), rejected_(rejected)
    {
    }

    Check check(const Record &record) const override
    {
        Check check = test_->check(record);
        if (rejected_ && !record.iteration)
        {
            check.verdict = Verdict::Failed;
        }
        return check;
    }

  private:
    std::unique_ptr<StoppingTest> test_;
    bool rejected_;
};

class SolveTest : public testing::TestWithParam<Setting>
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.options().set_string(Option::LinalgFactor, GetParam().solver);
        env.options().set_string(Option::IpmKkt, GetParam().kkt);
        env.events().add_hook(EventKind::Span, EventLevel::Info, keep());
    }

    biyos::Hook keep()
    {
        return [this](const Event &event) { record(event); };
    }

    void record(const Event &event)
    {
        if (begins(event))
        {
            spans.insert(event.module + "/" + event.text);
        }
    }

    biyos::Hook interrupting()
    {
        return [this](const Event &event) { interrupt(event); };
    }

    void interrupt(const Event &event)
    {
        if (begins(event) && event.module + "/" + event.text == kClaim)
        {
            env.interrupt().request();
        }
    }

    bool certifies()
    {
        const Lookup lookup(env.options());
        return env.registry().select<LinearSolver>(lookup)->capabilities().certified;
    }

    Result solve(const Model &model)
    {
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session);
    }

    Result solve(const Model &model, const Reals &start)
    {
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session, start);
    }

    Env env;
    std::multiset<std::string, std::less<>> spans;
};

class RecheckTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(native.registry(), native.pool());
        env.options().set_int(Option::IterationLimit, kLimit);
        env.events().add_hook(EventKind::Message, EventLevel::Debug, keep());
    }

    biyos::Hook keep()
    {
        return [this](const Event &event) { messages.insert(event.module + ": " + event.text); };
    }

    Result solve(std::string_view rejected)
    {
        biyos::linalg::add_bricks(env.registry(), env.pool());
        biyos::ipm::add_bricks(env.registry());
        biyos::presolve::add_bricks(env.registry());
        for (const std::string_view name : kNames)
        {
            env.registry().add<StoppingTest>(name, {}, rejecting(name, name == rejected));
        }
        Session session(env);
        session.change() = biyos::test::quadratic(ObjectiveSense::Minimize);
        return biyos::solver::solve(session);
    }

    biyos::Factory<StoppingTest> rejecting(std::string_view name, bool rejected)
    {
        return [this, name, rejected](const Lookup &lookup)
        {
            return std::make_unique<Rejecting>(native.registry().make<StoppingTest>(name, lookup),
                                               rejected);
        };
    }

    static constexpr Index kLimit = 20;

    Env native;
    Env env;
    std::set<std::string, std::less<>> messages;
};

TEST_P(SolveTest, Quadratic)
{
    const Result result = solve(biyos::test::quadratic(ObjectiveSense::Minimize));
    expect_result(result, quadratic_optimum(5.0), kLocal);
}

TEST_P(SolveTest, Maximize)
{
    const Result result = solve(biyos::test::quadratic(ObjectiveSense::Maximize));
    expect_result(result, quadratic_optimum(-5.0), kLocal);
}

TEST_P(SolveTest, Exponential)
{
    const Real low = std::exp(-0.5);
    const Real high = std::exp(0.5);
    const Result result = solve(biyos::test::exponential());
    expect_result(result,
                  {.x = {0.5, -0.5},
                   .rows = {low, 0.0},
                   .bounds = {high - low, 0.0},
                   .objective = high + low},
                  kLocal);
}

TEST_P(SolveTest, Signs)
{
    const Result result = solve(biyos::test::quadratic(ObjectiveSense::Minimize));
    EXPECT_GT(result.point.bounds[1], 0.0);
    EXPECT_GT(result.point.rows[1], 0.0);
    EXPECT_LT(result.point.rows[0], 0.0);
}

TEST_P(SolveTest, Upper)
{
    const Result result = solve(biyos::test::upper_bound());
    expect_result(result, {.x = {1.0}, .rows = {}, .bounds = {-1.0}, .objective = -1.5}, kGlobal);
    EXPECT_LT(result.point.bounds[0], 0.0);
}

TEST_P(SolveTest, Start)
{
    for (const Real start : {-1.5, 1.5})
    {
        Model model = biyos::test::double_well();
        model.set_starts(Family::Variable, std::array<Index, 1>{0}, std::array{start});
        const Result result = solve(model);
        expect_solved(result, kLocal);
        const Real x = result.point.x[0];
        EXPECT_NEAR(4.0 * x * x * x - 4.0 * x + 0.5, 0.0, kNear);
        EXPECT_GT(x * start, 0.0);
    }
}

TEST_P(SolveTest, ModelStart)
{
    const Model plain = biyos::test::double_well();
    for (const Real start : {-1.5, 1.5})
    {
        Model model = plain;
        model.set_starts(Family::Variable, std::array<Index, 1>{0}, std::array{start});
        EXPECT_EQ(solve(model).point.x, solve(plain, Reals{start}).point.x);
    }
    EXPECT_EQ(solve(plain).point.x, solve(plain, Reals{0.0}).point.x);
}

TEST_P(SolveTest, Warm)
{
    const std::array cases{
        std::pair{biyos::test::quadratic(ObjectiveSense::Minimize), kLocal},
        std::pair{biyos::test::upper_bound(), kGlobal},
    };
    for (const auto &[plain, ending] : cases)
    {
        const Result first = solve(plain);
        expect_solved(first, ending);
        Model model = plain;
        model.set_starts(Family::Variable, indices_of(first.point.x), first.point.x);
        const Reals &rows = first.point.rows;
        model.set_multiplier_starts(Family::Constraint, indices_of(rows), rows);
        model.set_multiplier_starts(Family::Variable,
                                    indices_of(first.point.bounds),
                                    first.point.bounds);
        const Result second = solve(model);
        expect_solved(second, ending);
        expect_near(second.point.x, first.point.x, "x");
    }
}

TEST_P(SolveTest, Infeasible)
{
    env.options().set_bool(Option::Presolve, false);
    env.options().set_bool(Option::PropTighten, false);
    env.options().set_string(Option::IpmGlobalize, "none");
    env.options().set_int(Option::IterationLimit, 30);
    const Model model = biyos::test::infeasible();
    for (const std::string correction : {"fixed", "inertia"})
    {
        env.options().set_string(Option::IpmCorrect, correction);
        const Result result = solve(model);
        EXPECT_EQ(result.termination, TerminationStatus::Infeasible) << correction;
        EXPECT_EQ(result.report.status, TerminationStatus::Infeasible) << correction;
        EXPECT_EQ(result.primal, ResultStatus::Infeasible) << correction;
        EXPECT_EQ(result.dual, ResultStatus::Certificate) << correction;
        EXPECT_EQ(result.claim, Claim::Global) << correction;
        EXPECT_EQ(result.bound, -kInfinity) << correction;
        const Check &certificate = check_of(result.report, biyos::stopping::kCertificate);
        EXPECT_EQ(certificate.verdict, Verdict::Passed) << correction;
        EXPECT_EQ(check_of(result.report, "iterations").verdict, Verdict::Failed) << correction;
        SCOPED_TRACE(correction);
        expect_ray(model, result, Tolerances(Lookup(env.options())).stationarity().relative);
    }
}

TEST_P(SolveTest, Unreachable)
{
    env.options().set_bool(Option::Presolve, false);
    env.options().set_bool(Option::PropTighten, false);
    const Model model = biyos::test::infeasible();
    const Result result = solve(model);
    expect_refuted(result);
    expect_ray(model, result, Tolerances(Lookup(env.options())).stationarity().relative);
    EXPECT_NEAR(result.point.x[0], 1.0, kNear);
}

TEST_P(SolveTest, Parallel)
{
    env.options().set_bool(Option::Presolve, false);
    env.options().set_bool(Option::PropTighten, false);
    env.options().set_int(Option::Stopping, BIYOS_STOP_KKT);
    env.options().set_int(Option::IterationLimit, 100);
    expect_refuted(solve(biyos::test::parallel(1e-3)));
}

TEST_P(SolveTest, Propagated)
{
    Model model = biyos::test::ring(0.0, -kInfinity, 1.0);
    model.set_variables(std::array<Index, 1>{0},
                        std::array{biyos::test::continuous(2.0, kInfinity)});
    int steps = 0;
    const auto count = [&steps](const Event &event) { steps += event.module == "ipm" ? 1 : 0; };
    env.events().add_hook(EventKind::Iteration, EventLevel::Info, count);
    const Result result = solve(model);
    EXPECT_EQ(result.termination, TerminationStatus::Infeasible);
    EXPECT_EQ(result.claim, Claim::Global);
    EXPECT_TRUE(spans.contains("solver/propagate"));
    EXPECT_TRUE(spans.contains("propagate/fbbt"));
    EXPECT_EQ(steps, 0);
    env.options().set_bool(Option::PropTighten, false);
    expect_refuted(solve(model));
    EXPECT_EQ(spans.count("propagate/fbbt"), 1U);
    EXPECT_GT(steps, 0);
}

TEST_P(SolveTest, HalfPlane)
{
    env.options().set_bool(Option::PropTighten, false);
    const Result infeasible = solve(biyos::test::half_plane(-1.0));
    expect_refuted(infeasible);
    expect_near(infeasible.point.x, {0.0, 0.0}, "x");
    const Result feasible = solve(biyos::test::half_plane(1.0));
    EXPECT_EQ(feasible.termination, TerminationStatus::Optimal);
    EXPECT_NEAR(feasible.point.x[0], 0.0, kNear);
}

TEST_P(SolveTest, Costly)
{
    for (const int preset : {BIYOS_STOP_AUTO, BIYOS_STOP_GAP})
    {
        SCOPED_TRACE(preset);
        env.options().set_int(Option::Stopping, preset);
        const Result result = solve(biyos::test::costly());
        expect_solved(result, kGlobal);
        expect_near(result.point.x, {1.0, 0.0}, "x");
    }
}

TEST_P(SolveTest, Flat)
{
    if (diagonal_only(GetParam()))
    {
        GTEST_SKIP() << kDiagonal;
    }
    const Result result = solve(biyos::test::weibull());
    EXPECT_NE(result.termination, TerminationStatus::LocallyInfeasible);
}

TEST_P(SolveTest, Underflow)
{
    env.options().set_bool(Option::PropTighten, false);
    env.options().set_int(Option::IterationLimit, 100);
    expect_refuted(solve(biyos::test::underflowing()));
}

TEST_P(SolveTest, Receding)
{
    env.options().set_bool(Option::Presolve, false);
    env.options().set_bool(Option::PropTighten, false);
    expect_refuted(solve(biyos::test::receding()));
    EXPECT_EQ(spans.count(kClaim), 2U);
}

TEST_P(SolveTest, Outside)
{
    env.options().set_bool(Option::PropTighten, false);
    const Result result = solve(biyos::test::ring(0.0, 1e3, kInfinity));
    EXPECT_EQ(result.termination, TerminationStatus::LocallyInfeasible);
    EXPECT_EQ(result.claim, Claim::Local);
    EXPECT_EQ(result.primal, ResultStatus::Infeasible);
    EXPECT_NE(result.dual, ResultStatus::Certificate);
}

TEST_P(SolveTest, Gap)
{
    env.options().set_int(Option::Stopping, BIYOS_STOP_GAP);
    const Result result = solve(biyos::test::spread(2000));
    expect_converged(result);
    EXPECT_EQ(check_of(result.report, biyos::stopping::kGap).verdict, Verdict::Passed);
    EXPECT_NEAR(result.objective, 1.0, 1e-6);
}

TEST_P(SolveTest, Inside)
{
    env.options().set_int(Option::Stopping, BIYOS_STOP_GAP);
    const Result result = solve(biyos::test::spread(200));
    expect_converged(result);
    EXPECT_GE((std::ranges::min)(result.point.x), 0.0);
    EXPECT_NEAR(result.objective, 1.0, env.options().get_double(Option::GapRel));
}

TEST_P(SolveTest, Tied)
{
    env.options().set_int(Option::Stopping, BIYOS_STOP_KKT);
    const Result result = solve(biyos::test::tied(1e4));
    expect_converged(result);
    expect_reached(result, -1e4, Tolerances(Lookup(env.options())));
    EXPECT_LE(result.point.x[0], 1e4);
}

TEST_P(SolveTest, Joined)
{
    constexpr Real kUpper = 1e12;
    env.options().set_int(Option::Stopping, BIYOS_STOP_KKT);
    const Result result = solve(biyos::test::joined(kUpper));
    const Reals &x = result.point.x;
    const Tolerances tolerances{Lookup(env.options())};
    expect_solved(result, kLocal);
    EXPECT_GT(x[0], kUpper);
    EXPECT_TRUE(tolerances.satisfies_upper(x[0], kUpper)) << x[0];
    EXPECT_TRUE(tolerances.satisfies_lower(x[0] + x[1], 1.0)) << x[0] + x[1];
}

TEST_P(SolveTest, Cost)
{
    const Reals costs = rising(200);
    const Result result = solve(biyos::test::simplex(costs));
    const Reals &x = result.point.x;
    const Real kept = cost_of(costs, x);
    const Real moved = cost_of(costs, positive(x));
    expect_solved(result, kGlobal);
    EXPECT_LT((std::ranges::min)(x), 0.0);
    EXPECT_GT(moved - kept, 1e-8);
    EXPECT_NEAR(result.objective, kept, 1e-12);
}

TEST_P(SolveTest, Crossed)
{
    constexpr Real kUpper = 1e4;
    Model model = biyos::test::joined(kUpper);
    model.set_variables(std::array<Index, 1>{1}, std::array{biyos::test::continuous(0.0, 1.0)});
    model.set_constraints(
        std::array<Index, 1>{0},
        std::array{Constraint{.function = 1, .lower = kUpper + 2.0, .upper = kInfinity}});
    const Result result = solve(model);
    EXPECT_EQ(result.primal, ResultStatus::Infeasible);
    EXPECT_LE(result.point.x[0], kUpper);
}

TEST_P(SolveTest, Missed)
{
    const Model model = biyos::test::short_row(biyos::test::continuous(3.0, 10.0), 5e-9);
    for (const Model &missed : {model, biyos::test::doubled(model)})
    {
        for (const bool presolve : {true, false})
        {
            SCOPED_TRACE(presolve);
            env.options().set_bool(Option::Presolve, presolve);
            const Result result = solve(missed);
            expect_solved(result, kGlobal);
            EXPECT_GT(result.objective, result.bound);
            expect_near(result.point.x, {3.0, 0.0}, "x");
        }
    }
}

TEST_P(SolveTest, MissedPinned)
{
    env.options().set_bool(Option::Presolve, false);
    const Model model = biyos::test::short_row(biyos::test::continuous(3.0, 3.0), 5e-9);
    const Result result = solve(model);
    expect_solved(result, kGlobal);
    EXPECT_GT(result.objective, result.bound);
    expect_near(result.point.x, {3.0, 0.0}, "x");
}

TEST_P(SolveTest, MissedTarget)
{
    env.options().set_bool(Option::Presolve, false);
    const Result result = solve(biyos::test::scaled_row(4e7 + 0.2));
    expect_solved(result, kGlobal);
    EXPECT_GT(result.objective, result.bound);
    expect_near(result.point.x, {4.0}, "x");
}

TEST_P(SolveTest, MissedAlone)
{
    Model model = biyos::test::short_row(biyos::test::continuous(3.0, 10.0), 5e-9);
    model.delete_objectives(std::array<Index, 1>{0});
    const Result result = solve(model);
    expect_solved(result, kGlobal);
    EXPECT_GT(result.bound, kCrossing);
    EXPECT_EQ(result.objective, 0.0);
}

TEST_P(SolveTest, Coarse)
{
    env.options().set_double(Option::FeasAbs, kCoarse);
    env.options().set_double(Option::FeasRel, kCoarse);
    for (const Real sense : {1.0, -1.0})
    {
        for (const bool presolve : {true, false})
        {
            SCOPED_TRACE(testing::Message() << sense << " " << presolve);
            env.options().set_bool(Option::Presolve, presolve);
            const Result result = solve(biyos::test::floored(sense));
            expect_solved(result, kGlobal);
            EXPECT_NEAR(result.bound, sense, kLoose);
            EXPECT_NEAR(result.objective, sense, kLoose);
        }
    }
}

TEST_P(SolveTest, MissedBeyond)
{
    env.options().set_bool(Option::PropTighten, false);
    const Model model = biyos::test::short_row(biyos::test::continuous(3.0, 10.0), 5e-7);
    for (const Model &missed : {model, biyos::test::doubled(model)})
    {
        for (const bool presolve : {true, false})
        {
            SCOPED_TRACE(presolve);
            env.options().set_bool(Option::Presolve, presolve);
            expect_refuted(solve(missed));
        }
    }
}

TEST_P(SolveTest, UndefinedRow)
{
    for (int status : kUndefined)
    {
        SCOPED_TRACE(status);
        const Result result = solve(capped(&status, -0.5 * kSteep * kCrossing));
        expect_solved(result, kLocal);
        EXPECT_LT(result.point.x[0], 0.0);
    }
}

TEST_P(SolveTest, UndefinedMiss)
{
    for (int status : kUndefined)
    {
        SCOPED_TRACE(status);
        const Result result = solve(capped(&status, -1.0));
        EXPECT_EQ(result.primal, ResultStatus::Infeasible);
        EXPECT_LT(result.point.x[0], 0.0);
    }
}

TEST_P(SolveTest, UndefinedCost)
{
    for (int status : kUndefined)
    {
        SCOPED_TRACE(status);
        Model model = punctured(&status);
        add_objective(model, 0, ObjectiveSense::Minimize);
        const Result result = solve(model);
        expect_solved(result, kLocal);
        EXPECT_LT(result.point.x[0], 0.0);
        EXPECT_EQ(result.objective, kSteep * result.point.x[0] + result.point.x[0]);
    }
}

TEST_P(SolveTest, Stopped)
{
    int status = -1;
    const Model model = capped(&status, -0.5 * kSteep * kCrossing);
    EXPECT_EQ(failure([&] { solve(model); }, ErrorKind::Callback),
              "callback: callback 0: function returned -1");
}

TEST_P(SolveTest, Auto)
{
    const Result result = solve(biyos::test::spread(10));
    expect_converged(result);
    EXPECT_TRUE(std::ranges::any_of(result.report.checks, gap));
}

TEST_P(SolveTest, Chosen)
{
    env.options().set_int(Option::Stopping, BIYOS_STOP_KKT);
    const Result result = solve(biyos::test::spread(10));
    expect_solved(result, kLocal);
    EXPECT_FALSE(std::ranges::any_of(result.report.checks, gap));
}

TEST_P(SolveTest, Convex)
{
    if (diagonal_only(GetParam()))
    {
        GTEST_SKIP() << kDiagonal;
    }
    const std::array models{biyos::test::bowl(ObjectiveSense::Minimize, 1.0, 0.5),
                            biyos::test::bowl(ObjectiveSense::Maximize, -1.0, 0.5)};
    env.options().set_double(Option::GapRel, kLoose);
    const Ending ending = certifies() ? kGlobal : kLocal;
    for (std::size_t k = 0; k < models.size(); ++k)
    {
        SCOPED_TRACE(k);
        const Result result = solve(models[k]);
        expect_solved(result, ending);
        EXPECT_EQ(std::isfinite(result.bound), certifies());
    }
}

TEST_P(SolveTest, Squares)
{
    const std::array models{biyos::test::bowl(ObjectiveSense::Minimize, 1.0),
                            biyos::test::bowl(ObjectiveSense::Maximize, -1.0),
                            biyos::test::ring(2.0, -kInfinity, 1.0)};
    env.options().set_double(Option::GapRel, kLoose);
    for (std::size_t k = 0; k < models.size(); ++k)
    {
        SCOPED_TRACE(k);
        const Result result = solve(models[k]);
        expect_solved(result, kGlobal);
        EXPECT_TRUE(std::isfinite(result.bound));
    }
}

TEST_P(SolveTest, Interrupted)
{
    env.options().set_double(Option::GapRel, kLoose);
    env.events().add_hook(EventKind::Span, EventLevel::Info, interrupting());
    const Result result = solve(biyos::test::bowl(ObjectiveSense::Minimize, 1.0));
    expect_solved(result, kLocal);
    EXPECT_EQ(result.bound, -kInfinity);
    EXPECT_EQ(spans.count(kClaim), 1U);
    EXPECT_EQ(spans.count(kBound), 0U);
}

TEST_P(SolveTest, Tight)
{
    const std::array models{biyos::test::bowl(ObjectiveSense::Minimize, 1.0),
                            biyos::test::ring(2.0, -kInfinity, 1.0)};
    for (std::size_t k = 0; k < models.size(); ++k)
    {
        SCOPED_TRACE(k);
        const Result result = solve(models[k]);
        expect_solved(result, kGlobal);
        EXPECT_TRUE(std::isfinite(result.bound));
        EXPECT_LE(result.bound, result.objective + kNear);
    }
}

TEST_P(SolveTest, Loose)
{
    const std::array models{biyos::test::bowl(ObjectiveSense::Minimize, 1.0),
                            biyos::test::ring(2.0, -kInfinity, 1.0)};
    env.options().set_int(Option::Stopping, BIYOS_STOP_KKT);
    for (std::size_t k = 0; k < models.size(); ++k)
    {
        SCOPED_TRACE(k);
        const Result result = solve(models[k]);
        expect_solved(result, kLocal);
        EXPECT_TRUE(std::isfinite(result.bound));
        EXPECT_LE(result.bound, result.objective + kNear);
    }
}

TEST_P(SolveTest, Nonconvex)
{
    std::vector models{biyos::test::bowl(ObjectiveSense::Minimize, -1.0),
                       biyos::test::ring(0.2, 1.0, kInfinity),
                       biyos::test::wave()};
    if (!diagonal_only(GetParam()))
    {
        models.push_back(biyos::test::bowl(ObjectiveSense::Minimize, 1.0, 3.0));
    }
    env.options().set_double(Option::GapRel, kLoose);
    for (std::size_t k = 0; k < models.size(); ++k)
    {
        SCOPED_TRACE(k);
        const Result result = solve(models[k]);
        expect_solved(result, kLocal);
        EXPECT_LT(result.bound, result.objective - kNear);
    }
}

TEST_P(SolveTest, Reach)
{
    const std::array models{Known{.model = biyos::test::ramp(0.0), .optimum = -1000.0},
                            Known{.model = biyos::test::logarithm(1e12), .optimum = std::log(1e12)},
                            Known{.model = biyos::test::logarithm(kInfinity), .optimum = kInfinity},
                            Known{.model = biyos::test::shallow(), .optimum = -0.25},
                            Known{.model = biyos::test::incline(), .optimum = -kInfinity}};
    for (const int preset : kPresets)
    {
        env.options().set_int(Option::Stopping, preset);
        for (std::size_t k = 0; k < models.size(); ++k)
        {
            SCOPED_TRACE(testing::Message() << preset << " " << k);
            expect_reached(solve(models[k].model),
                           models[k].optimum,
                           Tolerances(Lookup(env.options())));
        }
    }
}

TEST_P(SolveTest, Clamped)
{
    for (const int preset : kPresets)
    {
        SCOPED_TRACE(preset);
        env.options().set_int(Option::Stopping, preset);
        const Result result = solve(biyos::test::ramp(-kInfinity));
        EXPECT_NE(result.termination, TerminationStatus::Optimal);
        EXPECT_NE(result.claim, Claim::Global);
    }
}

TEST_P(SolveTest, Curved)
{
    env.options().set_string(Option::IpmKkt, "augmented");
    const Result result = solve(biyos::test::curved());
    expect_converged(result);
    EXPECT_NE(result.claim, Claim::None);
    EXPECT_NEAR(result.objective, -1.0, kNear);
}

TEST_P(SolveTest, Once)
{
    env.options().set_int(Option::Stopping, BIYOS_STOP_KKT);
    solve(biyos::test::exponential());
    EXPECT_EQ(spans.count(kClaim), 1U);
    EXPECT_EQ(spans.count(kBound), 1U);
    spans.clear();
    env.options().set_int(Option::IterationLimit, 1);
    const Result stopped = solve(biyos::test::exponential());
    EXPECT_EQ(stopped.claim, Claim::None);
    EXPECT_EQ(spans.count(kClaim), 1U);
    EXPECT_EQ(spans.count(kBound), 1U);
}

TEST_P(SolveTest, Nonlinear)
{
    const Result result = solve(biyos::test::quadratic(ObjectiveSense::Minimize));
    EXPECT_FALSE(std::ranges::any_of(result.report.checks, gap));
}

TEST_P(SolveTest, Spans)
{
    solve(biyos::test::exponential());
    EXPECT_TRUE(spans.contains("solver/solve"));
    EXPECT_TRUE(spans.contains("solver/check"));
    EXPECT_TRUE(spans.contains("solver/problem"));
    EXPECT_TRUE(spans.contains(kClaim));
    EXPECT_TRUE(spans.contains("presolve/reduce"));
    EXPECT_TRUE(spans.contains("presolve/postsolve"));
    EXPECT_TRUE(spans.contains("solver/point"));
    EXPECT_TRUE(spans.contains("solver/verify"));
    EXPECT_TRUE(spans.contains("solver/settle"));
    EXPECT_TRUE(spans.contains("solver/feasibility"));
}

TEST_P(SolveTest, Overflow)
{
    for (const char *globalize : {"filter", "none"})
    {
        SCOPED_TRACE(globalize);
        env.options().set_string(Option::IpmGlobalize, globalize);
        const Result result = solve(overflowing(), {kFar});
        expect_solved(result, kLocal);
        EXPECT_NEAR(result.point.x[0], std::log(2.0), kNear);
    }
}

TEST_P(SolveTest, OverflowStart)
{
    for (const char *globalize : {"filter", "none"})
    {
        SCOPED_TRACE(globalize);
        env.options().set_string(Option::IpmGlobalize, globalize);
        EXPECT_EQ(failure([&] { solve(overflowing(), {2.0 * kEdge}); }, ErrorKind::Callback),
                  "callback: callback 0: check 'finite output' failed: function output 0 is inf");
    }
}

INSTANTIATE_TEST_SUITE_P(Settings, SolveTest, testing::ValuesIn(settings()), setting_name);

TEST_F(RecheckTest, Feasibility)
{
    const Result result = solve(biyos::stopping::kFeasibility);
    EXPECT_EQ(result.termination, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(result.report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(result.claim, Claim::None);
    EXPECT_EQ(result.primal, ResultStatus::Infeasible);
    EXPECT_EQ(result.dual, ResultStatus::Feasible);
    EXPECT_TRUE(messages.contains(kRefusedFeasibility));
}

TEST_F(RecheckTest, Complementarity)
{
    const Result result = solve(biyos::stopping::kComplementarity);
    EXPECT_EQ(result.termination, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(result.claim, Claim::None);
    EXPECT_EQ(result.primal, ResultStatus::Feasible);
    EXPECT_EQ(result.dual, ResultStatus::Infeasible);
    EXPECT_TRUE(messages.contains(kRefusedComplementarity));
}

TEST_F(RecheckTest, Multiplier)
{
    native.options().set_int(Option::Stopping, BIYOS_STOP_KKT);
    native.options().set_bool(Option::PresolveSingle, false);
    native.events().add_hook(EventKind::Message, EventLevel::Debug, keep());
    Session session(native);
    session.change() = biyos::test::heavy_row(10);
    const Result result = biyos::solver::solve(session);
    EXPECT_EQ(result.termination, TerminationStatus::Optimal);
    EXPECT_EQ(result.claim, Claim::Global);
    EXPECT_TRUE(messages.contains(kRefusedComplementarity));
}

}
