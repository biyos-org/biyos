#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "equilibrium.hpp"
#include "io/nl/nl.hpp"
#include "ipm/form/pair.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/pairs/pairs.hpp"
#include "ipm/pairs/penalty.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <set>
#include <span>
#include <sstream>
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
using biyos::Timing;
using biyos::Tolerances;
using biyos::Variable;
using biyos::ipm::Pair;
using biyos::ipm::Pairing;
using biyos::ipm::Problem;
using biyos::solver::Result;
using biyos::stopping::Check;
using biyos::stopping::check_of;
using biyos::stopping::kComplementarity;
using biyos::stopping::kFeasibility;
using biyos::stopping::Kind;
using biyos::stopping::kStationarity;
using biyos::stopping::kStrong;
using biyos::stopping::Verdict;
using biyos::test::continuous;
using biyos::test::distance;
using biyos::test::Equilibrium;
using biyos::test::model_of;
using biyos::test::Polynomial;
using biyos::test::Relation;
using biyos::test::variable;

using Reals = std::vector<Real>;

constexpr Real kNear = 1e-4;
constexpr Index kLimit = 60;
constexpr Real kSteep = 1e7;
constexpr Real kDistance = 1e5;

constexpr std::string_view kBiactiveNlFile = R"(g3 1 1 0
 2 1 1 0 0
 0 0 1 0 0 0
 0 0
 0 0 0
 0 0 0 1
 0 0 0 0 0
 2 2
 0 0
 0 0 0 0 0
C0
n-1
O0 0
n0
r
5 1 1
b
2 0
3
k1
1
J0 2
0 1
1 1
G0 2
0 2
1 1
)";

Variable unbounded()
{
    return continuous(-kInfinity, kInfinity);
}

std::vector<Variable> plane()
{
    return {unbounded(), unbounded()};
}

Relation between(Real lower, Real upper)
{
    return {.function = variable(0), .lower = lower, .upper = upper, .multiplier = variable(1)};
}

Equilibrium nearest(const Reals &target, const Relation &relation)
{
    return {.variables = plane(), .objective = distance(target), .relations = {relation}};
}

Equilibrium ralph()
{
    return {.variables = plane(),
            .objective = {.quadratic = {{.row = 0, .column = 0, .coefficient = 1.0},
                                        {.row = 1, .column = 1, .coefficient = 1.0},
                                        {.row = 0, .column = 1, .coefficient = -4.0}}},
            .relations = {between(0.0, kInfinity)}};
}

Equilibrium scaled(Real slope)
{
    return {.variables = plane(),
            .objective = {.constant = 2.0,
                          .linear = {{.variable = 0, .coefficient = -2.0 * slope},
                                     {.variable = 1, .coefficient = -2.0}},
                          .quadratic = {{.row = 0, .column = 0, .coefficient = slope * slope},
                                        {.row = 1, .column = 1, .coefficient = 1.0}}},
            .relations = {between(0.0, kInfinity)}};
}

Equilibrium pulled(Real weight)
{
    return {.variables = plane(),
            .objective = {.linear = {{.variable = 0, .coefficient = -20.0 * weight},
                                     {.variable = 1, .coefficient = -20.0 * weight}},
                          .quadratic = {{.row = 0, .column = 0, .coefficient = 5.0 * weight},
                                        {.row = 1, .column = 1, .coefficient = 10.0 * weight}}},
            .relations = {between(0.0, kInfinity)}};
}

Polynomial square(Index index, Real shift)
{
    return {.constant = -shift, .quadratic = {{.row = index, .column = index, .coefficient = 1.0}}};
}

Polynomial above(Index index)
{
    return {
        .linear = {{.variable = index, .coefficient = 4.0}, {.variable = 2, .coefficient = -1.0}}};
}

Equilibrium wedge()
{
    return {.variables = {unbounded(), unbounded(), unbounded()},
            .objective = {.linear = {{.variable = 0, .coefficient = 1.0},
                                     {.variable = 1, .coefficient = 1.0},
                                     {.variable = 2, .coefficient = -1.0}}},
            .rows = {{.function = above(0)}, {.function = above(1)}},
            .relations = {between(0.0, kInfinity)}};
}

Equilibrium opposed()
{
    return {.variables = {continuous(0.0, 0.5), unbounded()},
            .objective = {.linear = {{.variable = 0, .coefficient = -9.0},
                                     {.variable = 1, .coefficient = -200.0}},
                          .quadratic = {{.row = 1, .column = 1, .coefficient = 100.0}}},
            .relations = {between(0.0, kInfinity)}};
}

Equilibrium tied()
{
    const Relation pulling{.function = variable(2), .multiplier = variable(3)};
    return {.variables = {continuous(0.0, 0.5), unbounded(), unbounded(), unbounded()},
            .objective = {.linear = {{.variable = 0, .coefficient = -0.5},
                                     {.variable = 1, .coefficient = -20.0},
                                     {.variable = 2, .coefficient = -200.0},
                                     {.variable = 3, .coefficient = -200.0}},
                          .quadratic = {{.row = 1, .column = 1, .coefficient = 10.0},
                                        {.row = 2, .column = 2, .coefficient = 50.0},
                                        {.row = 3, .column = 3, .coefficient = 100.0}}},
            .rows = {{.function = variable(0), .upper = 0.0}},
            .relations = {between(0.0, kInfinity), pulling}};
}

Equilibrium torn()
{
    return {.variables = {continuous(0.0, kInfinity), continuous(0.0, kInfinity)},
            .objective = variable(0),
            .rows = {{.function = {.linear = {{.variable = 0, .coefficient = -2.0}},
                                   .quadratic = {{.row = 0, .column = 0, .coefficient = 2.0},
                                                 {.row = 1, .column = 1, .coefficient = -1.0},
                                                 {.row = 0, .column = 1, .coefficient = -2.0}}},
                      .lower = -2.0,
                      .upper = -2.0},
                     {.function = {.linear = {{.variable = 0, .coefficient = 2.0},
                                              {.variable = 1, .coefficient = -1.0}},
                                   .quadratic = {{.row = 0, .column = 0, .coefficient = -1.0},
                                                 {.row = 0, .column = 1, .coefficient = 1.0}}},
                      .lower = 2.0}},
            .relations = {between(0.0, kInfinity)}};
}

Equilibrium centred()
{
    return {.variables = plane(),
            .objective = {.linear = {{.variable = 0, .coefficient = -1000.0},
                                     {.variable = 1, .coefficient = -30.0}},
                          .quadratic = {{.row = 0, .column = 0, .coefficient = 10000.0},
                                        {.row = 1, .column = 1, .coefficient = 100.0}}},
            .relations = {between(0.0, kInfinity)}};
}

Equilibrium held(Equilibrium problem)
{
    const Relation &relation = problem.relations.front();
    problem.variables[0] = continuous(relation.lower, relation.upper);
    return problem;
}

Equilibrium narrowed(const biyos::test::Row &row)
{
    Equilibrium problem = held(nearest({-1.0, -2.0}, between(0.0, kInfinity)));
    problem.rows = {row};
    return problem;
}

void expect_near(const Reals &found, const Reals &expected)
{
    ASSERT_EQ(found.size(), expected.size());
    for (std::size_t j = 0; j < found.size(); ++j)
    {
        EXPECT_NEAR(found[j], expected[j], kNear) << j;
    }
}

void expect_solved(const Result &result, const Reals &x, Real objective)
{
    EXPECT_EQ(result.termination, TerminationStatus::LocallySolved);
    EXPECT_EQ(result.claim, Claim::Local);
    for (const Check &check : result.report.checks)
    {
        if (check.kind == Kind::Convergence)
        {
            EXPECT_EQ(check.verdict, Verdict::Passed) << check.name;
        }
    }
    expect_near(result.point.x, x);
    EXPECT_NEAR(result.objective, objective, kNear);
}

Verdict verdict_of(const Result &result, std::string_view name)
{
    return check_of(result.report, name).verdict;
}

bool tests_gap(const Result &result)
{
    const std::vector<Check> &checks = result.report.checks;
    return std::ranges::find(checks, biyos::stopping::kGap, &Check::name) != checks.end();
}

class Idle final : public Pairing
{
  public:
    explicit Idle(std::vector<std::size_t> &prepared) : prepared_(prepared) {}

  private:
    Problem &do_prepare(Problem &inner,
                        std::span<const Pair> pairs,
                        const Tolerances &,
                        Timing) override
    {
        prepared_.push_back(pairs.size());
        return inner;
    }

    std::vector<std::size_t> &prepared_;
};

std::unique_ptr<Pairing> make_idle(std::vector<std::size_t> &prepared, const Lookup &)
{
    return std::make_unique<Idle>(prepared);
}

class ComplementTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        const auto keep = [this](const Event &event) { note(event); };
        env.events().add_hook(EventKind::Message, EventLevel::Debug, keep);
        env.events().add_hook(EventKind::Span, EventLevel::Info, span());
    }

    biyos::Hook span()
    {
        return [this](const Event &event) { spans.insert(event.module + "/" + event.text); };
    }

    void note(const Event &event)
    {
        if (event.text == "pair penalty raised")
        {
            penalties.push_back(event.fields.at(0).value);
        }
    }

    Result solve(const Model &model, const Reals &start)
    {
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session, start);
    }

    Result solve(const Equilibrium &problem, const Reals &start = {1.0, 1.0})
    {
        return solve(model_of(problem), start);
    }

    Real share_at(Index limit)
    {
        env.options().set_int(Option::IterationLimit, limit);
        const Result result = solve(torn(), {2.0, 2.0});
        EXPECT_EQ(result.termination, TerminationStatus::IterationLimit);
        const Check &check = check_of(result.report, kFeasibility);
        return check.value / check.threshold;
    }

    Env env;
    std::vector<std::string> penalties;
    std::set<std::string> spans;
};

}

TEST_F(ComplementTest, Bare)
{
    std::vector<std::size_t> prepared;
    env.registry().add<Pairing>("idle", {}, std::bind_front(make_idle, std::ref(prepared)));
    env.options().set_string(Option::IpmPairs, "idle");
    Equilibrium problem = nearest({1.0, 3.0}, between(0.0, 2.0));
    solve(problem);
    EXPECT_EQ(prepared, std::vector<std::size_t>{2});
    problem.relations = {between(1.0, 1.0)};
    solve(problem);
    problem.relations.clear();
    solve(problem);
    EXPECT_EQ(prepared.size(), 1U);
}

TEST_F(ComplementTest, Spans)
{
    Equilibrium problem = nearest({1.0, 3.0}, between(0.0, kInfinity));
    solve(problem);
    EXPECT_TRUE(spans.contains("solver/lift"));
    EXPECT_TRUE(spans.contains("solver/pairs"));
    spans.clear();
    problem.relations.clear();
    solve(problem);
    EXPECT_FALSE(spans.contains("solver/pairs"));
}

TEST_F(ComplementTest, Lower)
{
    expect_solved(solve(nearest({1.0, 3.0}, between(0.0, kInfinity))), {0.0, 3.0}, 1.0);
}

TEST_F(ComplementTest, Distant)
{
    Equilibrium problem = nearest({kDistance, 0.0}, between(0.0, kInfinity));
    problem.variables[0] = continuous(-1.0, kInfinity);
    expect_solved(solve(problem), {kDistance, 0.0}, 0.0);
}

TEST_F(ComplementTest, Biactive)
{
    expect_solved(solve(nearest({-1.0, -2.0}, between(0.0, kInfinity))), {0.0, 0.0}, 5.0);
}

TEST_F(ComplementTest, Upper)
{
    expect_solved(solve(nearest({3.0, -3.0}, between(-kInfinity, 2.0))), {2.0, -3.0}, 1.0);
}

TEST_F(ComplementTest, Box)
{
    expect_solved(solve(nearest({-1.0, 1.0}, between(0.0, 2.0))), {0.0, 1.0}, 1.0);
    expect_solved(solve(nearest({3.0, -1.0}, between(0.0, 2.0))), {2.0, -1.0}, 1.0);
    expect_solved(solve(nearest({1.0, 0.25}, between(0.0, 2.0))), {1.0, 0.0}, 0.0625);
}

TEST_F(ComplementTest, Pinned)
{
    expect_solved(solve(nearest({3.0, 2.0}, between(1.0, 1.0))), {1.0, 2.0}, 4.0);
}

TEST_F(ComplementTest, Free)
{
    expect_solved(solve(nearest({3.0, 2.0}, between(-kInfinity, kInfinity))), {3.0, 0.0}, 4.0);
}

TEST_F(ComplementTest, Nonlinear)
{
    const Relation relation{.function = square(0, 1.0), .multiplier = square(1, 4.0)};
    expect_solved(solve(nearest({2.0, 4.0}, relation), {1.0, 3.0}), {1.0, 4.0}, 1.0);
}

TEST_F(ComplementTest, File)
{
    std::istringstream input{std::string(kBiactiveNlFile)};
    const Model model = biyos::read_nl(env.stream(), input, "biactive.nl");
    expect_solved(solve(model, {0.0, 0.0}), {0.0, 1.0}, 1.0);
}

TEST_F(ComplementTest, Ralph)
{
    const Result result = solve(ralph());
    EXPECT_FALSE(penalties.empty());
    EXPECT_EQ(result.primal, ResultStatus::Feasible);
    EXPECT_EQ(verdict_of(result, kStationarity), Verdict::Passed);
    expect_near(result.point.x, {0.0, 0.0});
    EXPECT_NEAR(result.objective, 0.0, kNear);
}

TEST_F(ComplementTest, Bounded)
{
    Equilibrium problem = ralph();
    problem.variables[0] = continuous(0.0, kInfinity);
    const Result result = solve(problem);
    EXPECT_NE(result.termination, TerminationStatus::IterationLimit);
    EXPECT_EQ(result.primal, ResultStatus::Feasible);
    EXPECT_EQ(verdict_of(result, kStationarity), Verdict::Passed);
    EXPECT_EQ(verdict_of(result, kComplementarity), Verdict::Passed);
    expect_near(result.point.x, {0.0, 0.0});
}

TEST_F(ComplementTest, Held)
{
    for (const bool presolve : {false, true})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        const Relation box = between(0.0, 2.0);
        const Relation upper = between(-kInfinity, 2.0);
        expect_solved(solve(held(nearest({1.0, 3.0}, between(0.0, kInfinity)))), {0.0, 3.0}, 1.0);
        expect_solved(solve(held(nearest({-1.0, -2.0}, between(0.0, kInfinity)))), {0.0, 0.0}, 5.0);
        expect_solved(solve(held(nearest({3.0, -3.0}, upper))), {2.0, -3.0}, 1.0);
        expect_solved(solve(held(nearest({-1.0, 1.0}, box))), {0.0, 1.0}, 1.0);
        expect_solved(solve(held(nearest({3.0, -1.0}, box))), {2.0, -1.0}, 1.0);
        expect_solved(solve(held(nearest({1.0, 0.25}, box))), {1.0, 0.0}, 0.0625);
    }
}

TEST_F(ComplementTest, HeldBound)
{
    for (const bool presolve : {false, true})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        const Result result = solve(held(nearest({-1.0, -2.0}, between(0.0, kInfinity))));
        expect_solved(result, {0.0, 0.0}, 5.0);
        EXPECT_EQ(result.point.bounds[0], 0.0);
    }
}

TEST_F(ComplementTest, HeldMaximised)
{
    Equilibrium problem = held(nearest({1.0, 3.0}, between(0.0, kInfinity)));
    problem.sense = ObjectiveSense::Maximize;
    problem.objective = {
        .constant = -10.0,
        .linear = {{.variable = 0, .coefficient = 2.0}, {.variable = 1, .coefficient = 6.0}},
        .quadratic = {{.row = 0, .column = 0, .coefficient = -1.0},
                      {.row = 1, .column = 1, .coefficient = -1.0}}};
    expect_solved(solve(problem), {0.0, 3.0}, -1.0);
}

TEST_F(ComplementTest, HeldShared)
{
    const Relation second{.function = variable(0), .multiplier = variable(2)};
    const Equilibrium problem{.variables = {continuous(0.0, kInfinity), unbounded(), unbounded()},
                              .objective = distance({-1.0, -2.0, 3.0}),
                              .relations = {between(0.0, kInfinity), second}};
    expect_solved(solve(problem, {1.0, 1.0, 1.0}), {0.0, 0.0, 3.0}, 5.0);
}

TEST_F(ComplementTest, Wider)
{
    Equilibrium problem = nearest({3.0, -1.0}, between(0.0, 2.0));
    problem.variables[0] = continuous(0.0, 5.0);
    expect_solved(solve(problem), {2.0, -1.0}, 1.0);
}

TEST_F(ComplementTest, Tolerance)
{
    Model model = model_of(held(nearest({-1.0, -2.0}, between(0.0, kInfinity))));
    model.set_tolerances(biyos::Family::Complement,
                         std::array<Index, 1>{0},
                         std::array{1e-5},
                         std::array{1e-7});
    expect_solved(solve(model, {1.0, 1.0}), {0.0, 0.0}, 5.0);
}

TEST_F(ComplementTest, Narrowed)
{
    const Equilibrium tie = narrowed({.function = variable(0)});
    const Equilibrium raised = narrowed({.function = variable(0), .lower = 0.5});
    const Equilibrium fixed =
        narrowed({.function = variable(0), .lower = -kInfinity, .upper = 0.0});
    for (const bool presolve : {false, true})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        expect_solved(solve(tie), {0.0, 0.0}, 5.0);
        expect_solved(solve(raised), {0.5, 0.0}, 6.25);
        expect_solved(solve(fixed), {0.0, 0.0}, 5.0);
    }
}

TEST_F(ComplementTest, Folded)
{
    const Equilibrium problem{
        .variables = {continuous(0.0, kInfinity), unbounded()},
        .objective = {.linear = {{.variable = 0, .coefficient = -1.0},
                                 {.variable = 1, .coefficient = -0.5}},
                      .quadratic = {{.row = 0, .column = 0, .coefficient = 0.5},
                                    {.row = 0, .column = 1, .coefficient = 0.1},
                                    {.row = 1, .column = 1, .coefficient = 0.25}}},
        .sense = ObjectiveSense::Maximize,
        .rows = {{.function = variable(0), .lower = 0.5}},
        .relations = {
            {.function = variable(0),
             .multiplier = {.constant = 1.0, .linear = {{.variable = 1, .coefficient = 1.0}}}}}};
    for (const bool presolve : {false, true})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        expect_solved(solve(problem, {-2.4, 2.1}), {0.5, -1.0}, 0.325);
    }
}

TEST_F(ComplementTest, Scale)
{
    expect_solved(solve(scaled(100.0)), {0.0, 1.0}, 1.0);
}

TEST_F(ComplementTest, Maximised)
{
    Equilibrium problem = nearest({1.0, 3.0}, between(0.0, kInfinity));
    problem.sense = ObjectiveSense::Maximize;
    problem.objective = {
        .constant = -10.0,
        .linear = {{.variable = 0, .coefficient = 2.0}, {.variable = 1, .coefficient = 6.0}},
        .quadratic = {{.row = 0, .column = 0, .coefficient = -1.0},
                      {.row = 1, .column = 1, .coefficient = -1.0}}};
    expect_solved(solve(problem), {0.0, 3.0}, -1.0);
}

TEST_F(ComplementTest, Shared)
{
    const Relation second{.function = variable(0), .multiplier = variable(2)};
    const Equilibrium problem{.variables = {unbounded(), unbounded(), unbounded()},
                              .objective = distance({1.0, 3.0, 3.0}),
                              .relations = {between(0.0, kInfinity), second}};
    expect_solved(solve(problem, {1.0, 1.0, 1.0}), {0.0, 3.0, 3.0}, 1.0);
}

TEST_F(ComplementTest, Presolve)
{
    const Equilibrium problem{
        .variables = {unbounded(), unbounded(), continuous(2.0, 2.0)},
        .objective = distance({1.0, 3.0, 0.0}),
        .rows = {{.function = {.linear = {{.variable = 0, .coefficient = 1.0},
                                          {.variable = 2, .coefficient = 1.0}}},
                  .upper = 5.0},
                 {.function = variable(1), .lower = -9.0, .upper = 9.0}},
        .relations = {{.function = {.constant = -2.0,
                                    .linear = {{.variable = 0, .coefficient = 1.0},
                                               {.variable = 2, .coefficient = 1.0}}},
                       .multiplier = variable(1)}}};
    for (const bool presolve : {false, true})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        expect_solved(solve(problem, {1.0, 1.0, 2.0}), {0.0, 3.0, 2.0}, 5.0);
    }
}

TEST_F(ComplementTest, Unproved)
{
    Equilibrium problem{.variables = {continuous(0.0, 4.0), continuous(0.0, 4.0)},
                        .objective = {.linear = {{.variable = 0, .coefficient = -1.0},
                                                 {.variable = 1, .coefficient = 1.0}}},
                        .relations = {between(0.0, kInfinity)}};
    const Result result = solve(problem);
    expect_solved(result, {4.0, 0.0}, -4.0);
    EXPECT_TRUE(identical(result.bound, -kInfinity));
    problem.relations.clear();
    const Result relaxed = solve(problem);
    EXPECT_EQ(relaxed.claim, Claim::Global);
    EXPECT_NEAR(relaxed.bound, -4.0, kNear);
}

TEST_F(ComplementTest, Sizes)
{
    const Result result = solve(wedge(), {1.0, 1.0, 1.0});
    EXPECT_EQ(result.point.x.size(), 3U);
    EXPECT_EQ(result.point.rows.size(), 2U);
    EXPECT_EQ(result.point.bounds.size(), 3U);
}

TEST_F(ComplementTest, Weak)
{
    const Result result = solve(wedge(), {1.0, 1.0, 1.0});
    EXPECT_EQ(result.termination, TerminationStatus::NotSolved);
    EXPECT_EQ(result.claim, Claim::None);
    EXPECT_EQ(verdict_of(result, kFeasibility), Verdict::Passed);
    EXPECT_EQ(verdict_of(result, kStationarity), Verdict::Passed);
    EXPECT_EQ(verdict_of(result, kComplementarity), Verdict::Passed);
    EXPECT_EQ(verdict_of(result, kStrong), Verdict::Failed);
    expect_near(result.point.x, {0.0, 0.0, 0.0});
}

TEST_F(ComplementTest, Capped)
{
    env.options().set_int(Option::IterationLimit, kLimit);
    const Result result = solve(pulled(kSteep));
    EXPECT_EQ(result.termination, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(result.claim, Claim::None);
    ASSERT_FALSE(penalties.empty());
    EXPECT_EQ(penalties.back(), biyos::text_of(biyos::ipm::Dynamic::kCap));
}

TEST_F(ComplementTest, Preset)
{
    const Equilibrium problem{.variables = plane(),
                              .objective = {.linear = {{.variable = 0, .coefficient = 1.0},
                                                       {.variable = 1, .coefficient = 1.0}}},
                              .relations = {between(0.0, kInfinity)}};
    const Result automatic = solve(problem);
    expect_solved(automatic, {0.0, 0.0}, 0.0);
    EXPECT_FALSE(tests_gap(automatic));
    env.options().set_int(Option::Stopping, BIYOS_STOP_GAP);
    const Result chosen = solve(problem);
    EXPECT_TRUE(tests_gap(chosen));
    expect_solved(chosen, {0.0, 0.0}, 0.0);
}

TEST_F(ComplementTest, Opposed)
{
    env.options().set_int(Option::IterationLimit, kLimit);
    for (const bool presolve : {false, true})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        expect_solved(solve(opposed(), {0.25, 0.5}), {0.0, 1.0}, -100.0);
    }
}

TEST_F(ComplementTest, Tied)
{
    env.options().set_int(Option::IterationLimit, kLimit);
    for (const bool presolve : {false, true})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        expect_solved(solve(tied(), {0.25, 0.5, 1.0, 1.0}), {0.0, 1.0, 2.0, 0.0}, -210.0);
    }
}

TEST_F(ComplementTest, Torn)
{
    env.options().set_bool(Option::Presolve, false);
    const Real early = share_at(16);
    EXPECT_LT(share_at(28), early);
}

TEST_F(ComplementTest, Centred)
{
    env.options().set_int(Option::IterationLimit, kLimit);
    for (const bool presolve : {false, true})
    {
        SCOPED_TRACE(presolve);
        env.options().set_bool(Option::Presolve, presolve);
        expect_solved(solve(centred()), {0.05, 0.0}, -25.0);
        expect_solved(solve(held(centred())), {0.05, 0.0}, -25.0);
    }
}
