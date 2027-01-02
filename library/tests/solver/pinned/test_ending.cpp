#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "equilibrium.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "pinned.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Constraint;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::kLargest;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Option;
using biyos::Real;
using biyos::ResultStatus;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::solver::Result;
using biyos::stopping::check_of;
using biyos::stopping::Report;
using biyos::stopping::Verdict;
using biyos::test::above;
using biyos::test::add_row;
using biyos::test::below;
using biyos::test::buried;
using biyos::test::called;
using biyos::test::continuous;
using biyos::test::Equilibrium;
using biyos::test::kHuge;
using biyos::test::kLevel;
using biyos::test::kPlane;
using biyos::test::kSlopes;
using biyos::test::leaf;
using biyos::test::matched;
using biyos::test::model_of;
using biyos::test::origin;
using biyos::test::pinned_at;
using biyos::test::Row;
using biyos::test::saddle;
using biyos::test::separable;
using biyos::test::shaped;
using biyos::test::sloped;
using biyos::test::sum;
using biyos::test::variable;
using biyos::test::weighted;

using Reals = std::vector<Real>;

constexpr std::array kForms{"augmented", "normal"};
constexpr std::array kSides{0.0, 1.0};
constexpr std::string_view kEngine = "ipm/engine";
constexpr std::string_view kJudge = "solver/judge";
constexpr std::string_view kUnsettled = "solver: the only point left cannot be judged";
constexpr Real kSum = 2.0;
constexpr Real kAllowance = 2e-8;
constexpr Real kWithin = 0.999 * kAllowance;
constexpr Real kBeyond = 1.001 * kAllowance;
constexpr Real kRelative = 1e-8;
constexpr Real kFine = 6.0 * std::numeric_limits<Real>::epsilon();
constexpr Real kLoose = 1e-3;
constexpr Real kReach = 1.2;
constexpr Real kPeak = 1e308;
constexpr Real kGap = 1e-8;
constexpr std::size_t kFew = 4;
constexpr std::size_t kMany = 64;

class PinnedTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.options().set_bool(Option::Presolve, false);
        env.options().set_bool(Option::PropTighten, false);
        const auto keep = [this](const Event &event) { note(event); };
        env.events().add_hook(EventKind::Message, EventLevel::Warning, keep);
        env.events().add_hook(EventKind::Span, EventLevel::Info, keep);
    }

    void note(const Event &event)
    {
        if (event.kind == EventKind::Span)
        {
            spans.insert(event.module + "/" + event.text);
            return;
        }
        warnings.push_back(event.module + ": " + event.text);
    }

    Result solve(const Model &model)
    {
        spans.clear();
        warnings.clear();
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session);
    }

    Result solve(const Equilibrium &problem) { return solve(model_of(problem)); }

    template <typename Check> void each_form(const Equilibrium &problem, bool presolve, Check check)
    {
        env.options().set_bool(Option::Presolve, presolve);
        for (const char *form : kForms)
        {
            SCOPED_TRACE(std::string(form) + (presolve ? " with presolve" : ""));
            env.options().set_string(Option::IpmKkt, form);
            check(solve(problem));
            EXPECT_FALSE(spans.contains(std::string(kEngine)));
            EXPECT_TRUE(spans.contains(std::string(kJudge)));
        }
    }

    template <typename Check> void everywhere(const Equilibrium &problem, Check check)
    {
        each_form(problem, true, check);
        each_form(problem, false, check);
    }

    Env env;
    std::multiset<std::string> spans;
    std::vector<std::string> warnings;
};

Row blurred()
{
    return {.function = weighted({kHuge, 1.0, -kHuge}), .lower = 4.0};
}

Equilibrium hiding(Real value)
{
    const Row row{.function = weighted({kHuge, value, -kHuge}), .lower = -kInfinity, .upper = 0.0};
    return {.variables = pinned_at(Reals(3, 1.0)), .objective = variable(0), .rows = {row}};
}

Real floor_reaching(Real value)
{
    return value / (1.0 - kRelative);
}

Real ceiling_reaching(Real value)
{
    return value / (1.0 + kRelative);
}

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

void expect_unlimited(const Report &report)
{
    EXPECT_EQ(check_of(report, biyos::stopping::kIterations).value, 0.0);
    EXPECT_EQ(check_of(report, biyos::stopping::kDeadline).verdict, Verdict::Failed);
    EXPECT_EQ(check_of(report, biyos::stopping::kCertificate).verdict, Verdict::Skipped);
}

void expect_solved(const Result &result, Real objective)
{
    EXPECT_EQ(result.termination, TerminationStatus::LocallySolved);
    EXPECT_EQ(result.claim, Claim::Local);
    EXPECT_EQ(result.objective, objective);
}

void expect_proved(const Result &result)
{
    EXPECT_EQ(result.termination, TerminationStatus::Infeasible);
    EXPECT_EQ(result.claim, Claim::Global);
    EXPECT_EQ(result.primal, ResultStatus::Infeasible);
    EXPECT_EQ(result.dual, ResultStatus::Certificate);
    EXPECT_EQ(check_of(result.report, biyos::stopping::kCertificate).verdict, Verdict::Passed);
}

void expect_missed(const Result &result)
{
    EXPECT_EQ(result.termination, TerminationStatus::LocallyInfeasible);
    EXPECT_EQ(result.claim, Claim::Local);
    EXPECT_EQ(result.primal, ResultStatus::Infeasible);
    EXPECT_NE(result.dual, ResultStatus::Certificate);
}

void expect_trouble(const Result &result)
{
    EXPECT_EQ(result.termination, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(result.claim, Claim::None);
}

void expect_separates(const Result &result, const Reals &point)
{
    const Real y = result.point.rows[0];
    Real margin = y * kLevel;
    for (std::size_t j = 0; j < point.size(); ++j)
    {
        EXPECT_EQ(result.point.bounds[j], -y * kPlane[j]) << j;
        margin += result.point.bounds[j] * point[j];
    }
    EXPECT_GT(margin, 0.0);
}

}

TEST_F(PinnedTest, Origin)
{
    everywhere(origin(),
               [](const Result &result)
               {
                   expect_optimal(result, 0.0);
                   EXPECT_EQ(result.point.x, Reals(4, 0.0));
                   EXPECT_EQ(result.point.rows, Reals{0.0});
                   EXPECT_EQ(result.point.bounds, kSlopes);
                   expect_unlimited(result.report);
               });
}

TEST_F(PinnedTest, Leaves)
{
    for (const Reals &point : {Reals{0.0, -2.0, -1.0, 0.0}, Reals{2.0, 0.0, 1.0, 0.0}})
    {
        const auto check = [&](const Result &result)
        {
            expect_proved(result);
            EXPECT_EQ(result.point.x, point);
            expect_separates(result, point);
        };
        each_form(leaf(point), false, check);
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

TEST_F(PinnedTest, Signs)
{
    const Result result = solve(sum({above(1.0), above(3.0), below(1.0), below(3.0)}));
    expect_proved(result);
    EXPECT_EQ(result.point.rows, (Reals{0.0, 0.0, -1.0, 0.0}));
}

TEST_F(PinnedTest, Lenient)
{
    const Real half = 0.5 * kLoose;
    Model model = model_of(sum({above(3.0), above(kSum + half), below(kSum - half)}));
    model.set_tolerances(Family::Constraint,
                         std::array<Index, 2>{1, 2},
                         std::array{kLoose, kLoose},
                         std::array{0.0, 0.0});
    const Result result = solve(model);
    expect_proved(result);
    EXPECT_EQ(result.point.rows, (Reals{1.0 / 3.0, 0.0, 0.0}));
}

TEST_F(PinnedTest, Furthest)
{
    Model model = model_of(sum({above(3.0), above(kSum + kReach * kLoose)}));
    model.set_tolerances(Family::Constraint,
                         std::array<Index, 1>{0},
                         std::array{kLoose},
                         std::array{0.0});
    const Result result = solve(model);
    expect_proved(result);
    EXPECT_EQ(result.point.rows, (Reals{1.0 / 3.0, 0.0}));
}

TEST_F(PinnedTest, Hair)
{
    expect_optimal(solve(sum({above(kSum + kWithin)})), 1.0);
    expect_optimal(solve(sum({below(kSum - kWithin)})), 1.0);
    expect_proved(solve(sum({above(kSum + kBeyond)})));
    expect_proved(solve(sum({below(kSum - kBeyond)})));
}

TEST_F(PinnedTest, Edge)
{
    expect_optimal(solve(sum({above(floor_reaching(kSum - kFine))})), 1.0);
    expect_optimal(solve(sum({below(ceiling_reaching(kSum + kFine))})), 1.0);
    expect_proved(solve(sum({above(floor_reaching(kSum + kFine))})));
    expect_proved(solve(sum({below(ceiling_reaching(kSum - kFine))})));
}

TEST_F(PinnedTest, Brink)
{
    const Row crossed{.function = {.constant = 3.0}, .lower = -kInfinity, .upper = 2.99999997};
    expect_solved(solve(sum({crossed})), 1.0);
    const Row held{.function = {.constant = 3.0777988738688586}, .lower = 3.0777989046468477};
    expect_missed(solve(sum({held})));
}

TEST_F(PinnedTest, Rounding)
{
    const Equilibrium problem{.variables = pinned_at(Reals(3, 1.0)),
                              .objective = variable(0),
                              .rows = {blurred()}};
    const Result result = solve(problem);
    expect_missed(result);
    EXPECT_EQ(result.point.rows, Reals{0.0});
}

TEST_F(PinnedTest, Cancelled)
{
    for (const Real sense : {1.0, -1.0})
    {
        SCOPED_TRACE(sense);
        const Equilibrium problem{.variables = pinned_at(Reals(3, 1.0)),
                                  .objective = weighted({-sense, kHuge, -kHuge}),
                                  .sense = sense > 0.0 ? ObjectiveSense::Minimize
                                                       : ObjectiveSense::Maximize};
        const auto check = [&](const Result &result)
        {
            expect_solved(result, 0.0);
            EXPECT_LE(sense * result.bound, -1.0);
        };
        everywhere(problem, check);
    }
}

TEST_F(PinnedTest, Shadow)
{
    const Row proved = above(3.0);
    const Row rounded = blurred();
    Equilibrium problem{.variables = pinned_at(Reals(3, 1.0)), .objective = variable(0)};
    problem.rows = {proved, rounded};
    const Result first = solve(problem);
    expect_proved(first);
    EXPECT_EQ(first.point.rows, (Reals{1.0 / 3.0, 0.0}));
    problem.rows = {rounded, proved};
    const Result second = solve(problem);
    expect_proved(second);
    EXPECT_EQ(second.point.rows, (Reals{0.0, 1.0 / 3.0}));
    env.options().set_double(Option::TimeLimit, 0.0);
    expect_proved(solve(problem));
}

TEST_F(PinnedTest, Hidden)
{
    everywhere(hiding(-3.0),
               [](const Result &result)
               {
                   expect_solved(result, 1.0);
                   EXPECT_NEAR(result.bound, 1.0, kGap);
               });
}

TEST_F(PinnedTest, Exposed)
{
    everywhere(hiding(3.0), expect_missed);
}

TEST_F(PinnedTest, Crowd)
{
    Equilibrium problem{.variables = pinned_at(Reals(3, 1.0)), .objective = variable(0)};
    problem.rows.assign(kFew, blurred());
    expect_missed(solve(problem));
    const std::size_t few = spans.size();
    problem.rows.assign(kMany, blurred());
    expect_missed(solve(problem));
    EXPECT_EQ(spans.size(), few);
}

TEST_F(PinnedTest, Overflow)
{
    const Row wrapped{.function = weighted({kPeak, kPeak, -kPeak, -kPeak, -kPeak}), .lower = 0.0};
    Equilibrium problem{.variables = pinned_at(Reals(5, 1.0)),
                        .objective = variable(0),
                        .rows = {wrapped}};
    for (const bool presolve : {true, false})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        problem.rows[0].lower = 0.0;
        expect_trouble(solve(problem));
        EXPECT_EQ(warnings, std::vector<std::string>{"ipm: row 0 is not finite"});
        problem.rows[0].lower = -kInfinity;
        expect_optimal(solve(problem), 1.0);
        EXPECT_EQ(spans.contains(std::string(kEngine)), !presolve);
    }
}

TEST_F(PinnedTest, Dropped)
{
    env.options().set_bool(Option::Presolve, true);
    const Row steep{.function = weighted({kPeak}), .lower = 0.0};
    const auto capped = [&](Real upper)
    {
        return solve({.variables = {continuous(-kInfinity, upper)},
                      .objective = variable(0),
                      .sense = ObjectiveSense::Maximize,
                      .rows = {steep}});
    };
    const auto fixed = [&](Real x)
    {
        const Row equal{.function = variable(0), .lower = x, .upper = x};
        return solve({.variables = {continuous(-kInfinity, 2.0 * x)},
                      .objective = variable(0),
                      .rows = {steep, equal}});
    };
    const Result open = capped(1.0);
    EXPECT_EQ(open.termination, TerminationStatus::Optimal);
    EXPECT_NEAR(open.objective, 1.0, kLoose);
    expect_optimal(fixed(1.0), 1.0);
    EXPECT_TRUE(spans.contains(std::string(kJudge)));
    env.options().set_int(Option::IterationLimit, 100);
    for (const Result &past : {capped(10.0), fixed(10.0)})
    {
        EXPECT_EQ(past.claim, Claim::None);
        EXPECT_EQ(past.primal, ResultStatus::Infeasible);
        EXPECT_EQ(check_of(past.report, biyos::stopping::kFeasibility).verdict, Verdict::Failed);
    }
}

TEST_F(PinnedTest, Rounded)
{
    env.options().set_bool(Option::Presolve, true);
    const Real edge = kLargest / 3.0;
    const Row tripled{.function = weighted({3.0}), .upper = kLargest};
    const Row held{.function = variable(0), .lower = edge};
    expect_trouble(solve({.variables = {continuous(-kInfinity, kInfinity)},
                          .objective = variable(0),
                          .rows = {tripled, held}}));
    EXPECT_EQ(warnings, std::vector<std::string>{std::string(kUnsettled)});
    EXPECT_TRUE(spans.contains(std::string(kJudge)));
    EXPECT_FALSE(spans.contains(std::string(kEngine)));
}

TEST_F(PinnedTest, Overshoot)
{
    const Row beyond{.function = weighted({kPeak, 0.0}), .upper = -kPeak};
    for (const std::vector<Row> &rows : {std::vector{beyond}, std::vector{beyond, beyond}})
    {
        SCOPED_TRACE(rows.size());
        const Result result = solve(sum(rows));
        expect_proved(result);
        EXPECT_EQ(check_of(result.report, biyos::stopping::kFeasibility).value, kInfinity);
        EXPECT_TRUE(warnings.empty());
    }
}

TEST_F(PinnedTest, Nonlinear)
{
    expect_optimal(solve(shaped(BIYOS_OP_EXP, 0.0, 1.0)), 0.0);
    expect_optimal(solve(shaped(BIYOS_OP_SQRT, 2.0, std::sqrt(2.0))), 2.0);
    EXPECT_TRUE(warnings.empty());
    Model missed = shaped(BIYOS_OP_EXP, 0.0, 0.5);
    expect_proved(solve(missed));
    EXPECT_TRUE(warnings.empty());
    add_row(missed, {.function = variable(0), .lower = 1.0});
    const Result result = solve(missed);
    expect_proved(result);
    EXPECT_EQ(result.point.rows, (Reals{0.0, 1.0}));
}

TEST_F(PinnedTest, Buried)
{
    const Result result = solve(buried(kHuge, 3.0));
    expect_solved(result, 3.0);
    EXPECT_NEAR(result.bound, 3.0, kGap);
    expect_optimal(solve(buried(1.0, 0.0)), 0.0);
    expect_proved(solve(buried(1.0, 3.0)));
}

TEST_F(PinnedTest, Undefined)
{
    for (const Real upper : kSides)
    {
        SCOPED_TRACE(upper);
        expect_trouble(solve(shaped(BIYOS_OP_LOG, 0.0, upper)));
        EXPECT_EQ(warnings, std::vector<std::string>{"ipm: row 0 is not finite"});
    }
    Model model = sloped(BIYOS_OP_LOG, 0.0);
    expect_trouble(solve(model));
    EXPECT_EQ(warnings, std::vector<std::string>{"ipm: the objective is not finite"});
    add_row(model, {.function = variable(0), .lower = 1.0});
    expect_trouble(solve(model));
}

TEST_F(PinnedTest, Slope)
{
    expect_trouble(solve(sloped(BIYOS_OP_SQRT, 0.0)));
    EXPECT_EQ(warnings, std::vector<std::string>{std::string(kUnsettled)});
}

TEST_F(PinnedTest, Callback)
{
    int status = 1;
    const Result result = solve(called(&status, 3.0));
    expect_solved(result, 3.0 * (biyos::test::kSteep + 1.0));
    EXPECT_EQ(result.bound, -kInfinity);
    EXPECT_EQ(result.point.x, Reals{3.0});
    expect_trouble(solve(called(&status, 0.0)));
}

TEST_F(PinnedTest, Complement)
{
    const Result held = solve(matched(1.0, {}));
    expect_solved(held, 1.0);
    EXPECT_EQ(held.bound, -kInfinity);
    expect_missed(solve(matched(2.0, {})));
    expect_proved(solve(matched(1.0, {above(3.0)})));
}

TEST_F(PinnedTest, Limit)
{
    env.options().set_int(Option::IterationLimit, 0);
    env.options().set_double(Option::TimeLimit, 0.0);
    expect_optimal(solve(origin()), 0.0);
    expect_proved(solve(leaf({2.0, 0.0, 1.0, 0.0})));
}

TEST_F(PinnedTest, Reduced)
{
    env.options().set_bool(Option::Presolve, true);
    Equilibrium problem{.variables = {continuous(0.0, kReach)},
                        .objective = variable(0),
                        .rows = {{.function = variable(0), .lower = 1.0, .upper = 1.0}}};
    const Result linear = solve(problem);
    EXPECT_EQ(linear.termination, TerminationStatus::Optimal);
    EXPECT_EQ(linear.objective, 1.0);
    EXPECT_TRUE(spans.contains(std::string(kJudge)));
    problem.objective = separable({0.0}, {-1.0});
    expect_solved(solve(problem), -1.0);
    problem.rows.push_back({.function = separable({0.0}, {1.0}), .lower = 2.0});
    expect_missed(solve(problem));
    EXPECT_TRUE(spans.contains(std::string(kEngine)));
}

TEST_F(PinnedTest, Emptied)
{
    env.options().set_bool(Option::Presolve, true);
    env.options().set_bool(Option::PresolveEmpty, false);
    const Row left{.function = variable(0), .lower = -kInfinity, .upper = 0.0};
    const Row right{.function = variable(1), .lower = -kInfinity, .upper = 0.0};
    expect_proved(solve({.variables = {continuous(0.0, 10.0), continuous(0.0, 10.0)},
                         .objective = variable(0),
                         .rows = {left, right, above(1.0)}}));
    const Row fixed{.function = variable(0), .lower = 3.0, .upper = 3.0};
    const Row doubled{.function = weighted({2.0}), .lower = 7.0};
    expect_missed(solve({.variables = {continuous(-kInfinity, kInfinity)},
                         .objective = variable(0),
                         .rows = {fixed, doubled}}));
}
