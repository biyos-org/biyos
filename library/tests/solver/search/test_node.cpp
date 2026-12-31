#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/problem.hpp"
#include "mixed.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "refusal.hpp"
#include "rig.hpp"
#include "solver/result.hpp"
#include "solver/search/boxed.hpp"
#include "solver/search/node.hpp"
#include "timed.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{

using biyos::ErrorKind;
using biyos::identical;
using biyos::Index;
using biyos::Real;
using biyos::TimingTree;
using biyos::ipm::Bounds;
using biyos::ipm::Form;
using biyos::solver::Result;
using biyos::solver::search::Boxed;
using biyos::solver::search::NodeResult;
using biyos::test::bowl;
using biyos::test::built;
using biyos::test::failure;
using biyos::test::Mixed;
using biyos::test::Rig;
using biyos::test::Setup;
using biyos::test::under;
using biyos::tree::Candidate;
using biyos::tree::Outcome;

using Side = std::array<Real, 2>;

constexpr Side kLower{0.0, 0.0};
constexpr Side kUpper{4.0, 4.0};
constexpr Side kRaised{2.0, 0.0};
constexpr Side kFixed{1.0, 0.0};
constexpr Side kFixedTop{1.0, 4.0};
constexpr Side kFloored{0.0, 4.0};
constexpr Side kCorner{4.0, 2.0};
constexpr Side kOpenLower{0.0, -biyos::kInfinity};
constexpr Side kOpenUpper{4.0, biyos::kInfinity};
constexpr std::array kLimits{0, 1, 2, 3, 5, 8};
constexpr std::array kEarly{0, 1};
constexpr std::array kPresolve{true, false};
constexpr Real kPush = 30.0;
constexpr Real kFloor = 4.5;
constexpr Real kCap = 3.0;
constexpr Real kOutside = 9.0;
constexpr Real kWide = 1e12;
constexpr Real kDemand = 2.000008;
constexpr std::array kCeilings{1.0, 1.000008, 1.1, 2.0};

Mixed concave()
{
    Mixed mixed = bowl();
    mixed.squares = {-1.0, 1.0};
    return mixed;
}

Mixed pushed()
{
    Mixed mixed = bowl();
    mixed.linear = {-kPush, kPush};
    return mixed;
}

Mixed floored()
{
    Mixed mixed = bowl();
    mixed.rows[0].lower = kFloor;
    return mixed;
}

Mixed unmatched()
{
    return {
        .columns = {biyos::test::continuous(1.0, 3.0),
                    biyos::test::continuous(-3.0, 0.0),
                    biyos::test::integer(1.0, 3.0),
                    biyos::test::integer(1.0, 3.0)},
        .linear = {-3.0, 0.0, 2.0, -2.0},
        .squares = {0.0, 1.0, 0.0, 0.0},
        .rows = {{.linear = {-1.0, -1.0, -1.0, 3.0}, .squares = {}, .lower = -1.0, .upper = -1.0},
                 {.linear = {3.0, 1.0, 0.0, 0.0},
                  .squares = {},
                  .lower = -biyos::kInfinity,
                  .upper = 4.0}},
        .sense = biyos::ObjectiveSense::Minimize};
}

Mixed crowded()
{
    const auto unit = biyos::test::continuous(0.0, 1.0);
    return {
        .columns = {biyos::test::continuous(-100.0, 100.0),
                    unit,
                    unit,
                    unit,
                    biyos::test::integer(0.0, 1.0)},
        .linear = {10.0, 0.0, 0.0, 0.0, 0.0},
        .squares = {0.0, 1.0, 0.0, 0.0, 0.0},
        .rows = {{.linear = {1.0, 0.0, 0.0, 0.0, 0.0}, .squares = {}, .lower = 2.0, .upper = 2.0},
                 {.linear = {1.0, 1.0, 1.0, 1.0, 0.0},
                  .squares = {},
                  .lower = 4.0,
                  .upper = biyos::kInfinity},
                 {.linear = {0.0, 1.0, 1.0, 0.0, 0.0},
                  .squares = {},
                  .lower = -biyos::kInfinity,
                  .upper = 1.0},
                 {.linear = {0.0, 0.0, 1.0, 1.0, 0.0},
                  .squares = {},
                  .lower = -biyos::kInfinity,
                  .upper = 1.0},
                 {.linear = {0.0, 1.0, 0.0, 1.0, 0.0},
                  .squares = {},
                  .lower = -biyos::kInfinity,
                  .upper = 1.0}},
        .sense = biyos::ObjectiveSense::Minimize};
}

Mixed ring(Mixed mixed, Real radius)
{
    mixed.rows.push_back(
        {.linear = {0.0, 0.0}, .squares = {1.0, 1.0}, .lower = radius, .upper = biyos::kInfinity});
    return mixed;
}

Mixed free()
{
    Mixed mixed = bowl();
    mixed.columns[1] = biyos::test::continuous(-biyos::kInfinity, biyos::kInfinity);
    return mixed;
}

Mixed capped()
{
    Mixed mixed = free();
    mixed.linear[1] = -2.0 * kCap - 2.0;
    mixed.rows.push_back({.linear = {0.0, 1.0}, .squares = {}, .lower = -kCap, .upper = kCap});
    return mixed;
}

Mixed flipped()
{
    Mixed mixed = bowl();
    mixed.linear = {2.8, 4.6};
    mixed.squares = {-1.0, -1.0};
    mixed.sense = biyos::ObjectiveSense::Maximize;
    return mixed;
}

Mixed tied()
{
    return {
        .columns = {biyos::test::continuous(0.0, kWide),
                    biyos::test::continuous(-biyos::kInfinity, biyos::kInfinity)},
        .linear = {-0.5, 1.0},
        .squares = {},
        .rows = {{.linear = {1.0, 1.0}, .squares = {}, .lower = 1.0, .upper = biyos::kInfinity}},
        .sense = biyos::ObjectiveSense::Minimize};
}

Mixed ceiling(Real cap)
{
    return {
        .columns = {biyos::test::integer(0.0, 4.0), biyos::test::continuous(0.0, 4.0)},
        .linear = {-1.0, 1.0},
        .squares = {},
        .rows =
            {{.linear = {1.0, 0.0}, .squares = {}, .lower = -biyos::kInfinity, .upper = cap},
             {.linear = {1.0, 1.0}, .squares = {}, .lower = kDemand, .upper = biyos::kInfinity}},
        .sense = biyos::ObjectiveSense::Minimize};
}

Mixed band(Real cap)
{
    Mixed mixed = ceiling(cap);
    mixed.rows[0].lower = 1.0;
    return mixed;
}

Mixed raised(Real floor)
{
    return {
        .columns = {biyos::test::integer(floor, 4.0), biyos::test::continuous(0.0, 4.0)},
        .linear = {2.0, 1.0},
        .squares = {},
        .rows = {{.linear = {1.0, 0.0}, .squares = {}, .lower = 1.0, .upper = biyos::kInfinity},
                 {.linear = {1.0, 1.0}, .squares = {}, .lower = 2.0, .upper = biyos::kInfinity}},
        .sense = biyos::ObjectiveSense::Minimize};
}

Mixed fixed_ceiling(Real cap)
{
    Mixed mixed = ceiling(cap + 1.0);
    mixed.columns.push_back(biyos::test::continuous(1.0, 1.0));
    mixed.linear.push_back(0.0);
    mixed.rows[0].linear.push_back(1.0);
    mixed.rows[1].linear.push_back(0.0);
    return mixed;
}

biyos::Model repeated(Real centre)
{
    biyos::Model model = biyos::test::paired({.centre = centre});
    model.set_variables(std::array<Index, 1>{0},
                        std::array{biyos::test::continuous(0.0, biyos::kInfinity)});
    return model;
}

NodeResult solved_at(Rig &rig, Real lower, Real upper)
{
    const biyos::tree::Box whole = rig.node.box().value();
    std::vector<Real> low(whole.lower().begin(), whole.lower().end());
    std::vector<Real> high(whole.upper().begin(), whole.upper().end());
    low[0] = lower;
    high[0] = upper;
    return rig.solve(low, high);
}

Real sum(std::span<const Real> x)
{
    return std::accumulate(x.begin(), x.end(), 0.0);
}

bool settling(const TimingTree::Node &timed)
{
    return timed.name == "settle";
}

class NodeTest : public testing::Test
{
  protected:
    static void expect_valid(Rig &rig,
                             const NodeResult &solved,
                             const Side &lower,
                             const Side &upper)
    {
        const Result relaxed = rig.relaxation(lower, upper);
        const Real optimum = rig.problem.sense() * relaxed.objective;
        EXPECT_EQ(solved.evaluation.outcome, Outcome::Bounded);
        if (solved.evaluation.proved)
        {
            EXPECT_LE(solved.evaluation.bound, optimum + rig.noise(optimum));
        }
    }

    static void expect_dual(Rig &rig, const Side &lower, const Side &upper)
    {
        const NodeResult solved = rig.solve(lower, upper);
        const Result relaxed = rig.relaxation(lower, upper);
        const Real optimum = rig.problem.sense() * relaxed.objective;
        const Real dual = rig.dual(relaxed, lower, upper);
        ASSERT_EQ(solved.evaluation.outcome, Outcome::Bounded);
        EXPECT_TRUE(solved.evaluation.proved);
        EXPECT_LE(solved.evaluation.bound, optimum + rig.noise(optimum));
        EXPECT_NEAR(solved.evaluation.bound, dual, rig.noise(dual));
    }

    static void expect_reached(Rig &rig, const NodeResult &solved)
    {
        EXPECT_EQ(solved.evaluation.outcome, Outcome::Bounded);
        EXPECT_FALSE(solved.evaluation.proved);
        ASSERT_TRUE(solved.converged);
        ASSERT_TRUE(solved.point);
        EXPECT_TRUE(identical(solved.evaluation.bound, rig.problem.objective(*solved.point)));
    }

    static void expect_held(Real centre, Real lower, Real upper, Real objective)
    {
        SCOPED_TRACE(centre);
        Rig rig(repeated(centre));
        ASSERT_EQ(rig.lift.columns.size(), 1U);
        solved_at(rig, lower, upper);
        const std::optional<Candidate> candidate = rig.node.round();
        ASSERT_TRUE(candidate);
        EXPECT_TRUE(candidate->converged);
        EXPECT_NEAR(candidate->objective, objective, 1e-5);
    }

    static void expect_used(Mixed (*made)(Real cap), Real lower, Real upper)
    {
        expect_used(made, made(1.0), lower, upper);
    }

    static void expect_used(Mixed (*made)(Real cap), const Mixed &reference, Real lower, Real upper)
    {
        Rig baseline(built(reference));
        const Index limit = solved_at(baseline, lower, upper).iterations;
        for (const Real cap : kCeilings)
        {
            SCOPED_TRACE(cap);
            Rig rig(built(made(cap)));
            const NodeResult solved = solved_at(rig, lower, upper);
            const std::optional<Candidate> candidate = rig.node.round();
            EXPECT_LE(solved.iterations, limit);
            ASSERT_TRUE(candidate);
            EXPECT_TRUE(candidate->converged);
        }
    }
};

}

TEST_F(NodeTest, Dual)
{
    Rig rig(built(bowl()));
    expect_dual(rig, kLower, kUpper);
    expect_dual(rig, kRaised, kUpper);
}

TEST_F(NodeTest, Ceiling)
{
    expect_used(ceiling, 1.0, 1.0);
}

TEST_F(NodeTest, CeilingSide)
{
    expect_used(ceiling, 0.0, 1.0);
}

TEST_F(NodeTest, CeilingAdjacent)
{
    const Real below = std::nextafter(1.0, 0.0);
    Rig baseline(built(ceiling(2.0)));
    const Index limit = solved_at(baseline, 0.0, below).iterations;
    Rig rig(built(ceiling(1.0)));
    const NodeResult solved = solved_at(rig, 0.0, below);
    EXPECT_LE(solved.iterations, limit);
    EXPECT_TRUE(solved.converged);
    EXPECT_FALSE(rig.node.round());
}

TEST_F(NodeTest, Band)
{
    expect_used(band, ceiling(1.0), 1.0, 1.0);
}

TEST_F(NodeTest, FixedCeiling)
{
    expect_used(fixed_ceiling, 1.0, 1.0);
}

TEST_F(NodeTest, Floor)
{
    Rig rig(built(bowl()));
    const NodeResult solved = rig.solve(kLower, kFloored);
    expect_valid(rig, solved, kLower, kFloored);
    EXPECT_TRUE(solved.evaluation.proved);
    const Result root = rig.relaxation(kLower, kUpper);
    EXPECT_GT(solved.evaluation.bound, rig.problem.sense() * root.objective);
}

TEST_F(NodeTest, Pinned)
{
    Mixed mixed = bowl();
    mixed.columns[0] = {.kind = biyos::VariableKind::Binary, .lower = 0.0, .upper = 1.0};
    Rig rig(built(mixed));
    const Bounds whole = rig.presolved.variable_bounds();
    std::vector<Real> lower(whole.lower.begin(), whole.lower.end());
    std::vector<Real> upper(whole.upper.begin(), whole.upper.end());
    lower[0] = kFixed[0];
    upper[0] = kFixed[0];
    Boxed boxed(rig.presolved, {.lower = lower, .upper = upper, .own = whole.own});
    const Form form = Form::build(boxed, rig.lookup, rig.timing);
    EXPECT_EQ(form.counts().variables, rig.presolved.shape().variables - 1);
    const NodeResult solved = rig.solve(kFixed, kFixedTop);
    expect_valid(rig, solved, kFixed, kFixedTop);
}

TEST_F(NodeTest, AllPinned)
{
    for (const bool presolve : kPresolve)
    {
        SCOPED_TRACE(presolve);
        Rig rig(built(bowl()), {.presolve = presolve});
        const NodeResult solved = rig.solve(kFixed, kFixed);
        EXPECT_EQ(solved.iterations, 0);
        EXPECT_TRUE(solved.converged);
        ASSERT_TRUE(solved.point);
        EXPECT_TRUE(std::ranges::equal(*solved.point, kFixed, identical));
        expect_valid(rig, solved, kFixed, kFixed);
        EXPECT_TRUE(solved.evaluation.proved);
    }
}

TEST_F(NodeTest, AllPinnedMiss)
{
    for (const bool presolve : kPresolve)
    {
        SCOPED_TRACE(presolve);
        Rig rig(built(bowl()), {.presolve = presolve});
        const NodeResult solved = rig.solve(kCorner, kCorner);
        EXPECT_EQ(solved.iterations, 0);
        EXPECT_EQ(solved.evaluation.outcome, Outcome::Infeasible);
        EXPECT_TRUE(solved.evaluation.proved);
        EXPECT_FALSE(solved.evaluation.candidate);
    }
}

TEST_F(NodeTest, Empty)
{
    Rig rig(built(bowl()));
    const NodeResult solved = rig.solve(kCorner, kUpper);
    EXPECT_EQ(solved.evaluation.outcome, Outcome::Infeasible);
    EXPECT_TRUE(solved.evaluation.proved);
    EXPECT_TRUE(identical(solved.evaluation.bound, biyos::kInfinity));
    EXPECT_FALSE(solved.evaluation.candidate);
}

TEST_F(NodeTest, Limited)
{
    for (const int limit : kLimits)
    {
        SCOPED_TRACE(limit);
        Rig rig(built(bowl()), {.limit = limit});
        const NodeResult solved = rig.solve(kRaised, kUpper);
        EXPECT_LE(solved.iterations, limit);
        expect_valid(rig, solved, kRaised, kUpper);
    }
}

TEST_F(NodeTest, Concave)
{
    Rig rig(built(concave()));
    const NodeResult solved = rig.solve(kLower, kUpper);
    EXPECT_EQ(solved.evaluation.outcome, Outcome::Bounded);
    EXPECT_FALSE(solved.evaluation.proved);
    ASSERT_TRUE(solved.point);
    EXPECT_TRUE(identical(solved.evaluation.bound, rig.problem.objective(*solved.point)));
}

TEST_F(NodeTest, Unsettled)
{
    for (const int limit : kEarly)
    {
        SCOPED_TRACE(limit);
        Rig rig(built(concave()), {.limit = limit});
        const NodeResult solved = rig.solve(kLower, kUpper);
        EXPECT_FALSE(solved.converged);
        EXPECT_EQ(solved.evaluation.outcome, Outcome::Bounded);
        EXPECT_FALSE(solved.evaluation.proved);
        EXPECT_TRUE(identical(solved.evaluation.bound, -biyos::kInfinity));
    }
}

TEST_F(NodeTest, Stopped)
{
    for (const int limit : kEarly)
    {
        SCOPED_TRACE(limit);
        Rig rig(built(ring(bowl(), kOutside)), {.limit = limit});
        const NodeResult solved = rig.solve(kLower, kUpper);
        EXPECT_FALSE(solved.converged);
        EXPECT_TRUE(solved.evaluation.proved);
        EXPECT_TRUE(std::isfinite(solved.evaluation.bound));
        expect_valid(rig, solved, kLower, kUpper);
    }
}

TEST_F(NodeTest, Refuted)
{
    for (const int limit : kEarly)
    {
        SCOPED_TRACE(limit);
        Rig rig(built(concave()), {.limit = limit});
        const NodeResult solved = rig.solve(kCorner, kUpper);
        EXPECT_FALSE(solved.converged);
        EXPECT_EQ(solved.evaluation.outcome, Outcome::Infeasible);
        EXPECT_TRUE(solved.evaluation.proved);
    }
}

TEST_F(NodeTest, Restored)
{
    const std::array lower{1.0, -3.0, 1.0, 1.0};
    const std::array upper{3.0, 0.0, 2.0, 3.0};
    Rig rig(built(unmatched()));
    const NodeResult solved = rig.solve(lower, upper);
    EXPECT_EQ(solved.evaluation.outcome, Outcome::Infeasible);
    EXPECT_TRUE(solved.evaluation.proved);
}

TEST_F(NodeTest, Crowded)
{
    for (const bool presolve : kPresolve)
    {
        Rig rig(built(crowded()), {.presolve = presolve});
        const biyos::tree::Box whole = rig.node.box().value();
        const NodeResult solved = rig.solve(whole.lower(), whole.upper());
        EXPECT_EQ(solved.evaluation.outcome, Outcome::Infeasible) << presolve;
        EXPECT_TRUE(solved.evaluation.proved) << presolve;
    }
}

TEST_F(NodeTest, Open)
{
    Rig rig(built(free()));
    const NodeResult solved = rig.solve(kOpenLower, kOpenUpper);
    EXPECT_EQ(solved.evaluation.outcome, Outcome::Bounded);
    EXPECT_FALSE(solved.evaluation.proved);
    ASSERT_TRUE(solved.point);
    EXPECT_TRUE(identical(solved.evaluation.bound, rig.problem.objective(*solved.point)));
}

TEST_F(NodeTest, Derived)
{
    Rig rig(built(capped()));
    const biyos::tree::Box whole = rig.node.box().value();
    ASSERT_TRUE(identical(whole.lower()[1], -kCap));
    ASSERT_TRUE(identical(whole.upper()[1], kCap));
    const NodeResult solved = rig.solve(whole.lower(), whole.upper());
    EXPECT_EQ(solved.evaluation.outcome, Outcome::Bounded);
    EXPECT_FALSE(solved.evaluation.proved);
}

TEST_F(NodeTest, Hull)
{
    for (const int limit : kLimits)
    {
        SCOPED_TRACE(limit);
        Rig near(built(raised(0.75)), {.limit = limit});
        Rig far(built(raised(0.25)), {.limit = limit});
        const NodeResult one = solved_at(near, 1.0, 4.0);
        const NodeResult other = solved_at(far, 1.0, 4.0);
        ASSERT_TRUE(one.evaluation.proved);
        EXPECT_TRUE(other.evaluation.proved);
        EXPECT_TRUE(identical(one.evaluation.bound, other.evaluation.bound));
    }
}

TEST_F(NodeTest, Drifted)
{
    Rig rig(built(free()), {.limit = 1});
    const NodeResult solved = rig.solve(kOpenLower, kOpenUpper);
    EXPECT_EQ(solved.evaluation.outcome, Outcome::Bounded);
    EXPECT_TRUE(solved.evaluation.proved);
    EXPECT_TRUE(identical(solved.evaluation.bound, -biyos::kInfinity));
}

TEST_F(NodeTest, Row)
{
    Rig rig(built(ring(bowl(), 1.0)));
    const NodeResult solved = rig.solve(kLower, kUpper);
    expect_reached(rig, solved);
    const Real reached = solved.evaluation.bound;
    EXPECT_LE(solved.evaluation.exact, reached);
    EXPECT_NEAR(solved.evaluation.exact, reached, 1e-5);
}

TEST_F(NodeTest, Active)
{
    for (const Mixed &mixed : {bowl(), flipped(), free()})
    {
        for (const bool presolve : kPresolve)
        {
            SCOPED_TRACE(presolve);
            Rig rig(built(ring(mixed, kOutside)), {.presolve = presolve});
            const biyos::tree::Box whole = rig.node.box().value();
            const NodeResult solved = rig.solve(whole.lower(), whole.upper());
            expect_reached(rig, solved);
            EXPECT_LT(solved.evaluation.exact, solved.evaluation.bound);
            EXPECT_LT(rig.node.exact(rig.timing), solved.evaluation.bound);
        }
    }
}

TEST_F(NodeTest, Unraised)
{
    const Mixed mixed{
        .columns = {biyos::test::integer(0.0, 4.0)},
        .linear = {1.0},
        .squares = {},
        .rows = {{.linear = {0.0}, .squares = {1.0}, .lower = 6.0, .upper = biyos::kInfinity}},
        .sense = biyos::ObjectiveSense::Minimize};
    Rig rig(built(mixed));
    const biyos::tree::Box whole = rig.node.box().value();
    const NodeResult solved = rig.solve(whole.lower(), whole.upper());
    expect_reached(rig, solved);
    EXPECT_NEAR(solved.evaluation.bound, std::sqrt(6.0), 1e-5);
}

TEST_F(NodeTest, Local)
{
    Rig rig(built(ring(bowl(), 50.0)));
    const NodeResult solved = rig.solve(kLower, kUpper);
    EXPECT_EQ(solved.evaluation.outcome, Outcome::Infeasible);
    EXPECT_FALSE(solved.evaluation.proved);
    EXPECT_TRUE(identical(solved.evaluation.bound, biyos::kInfinity));
    EXPECT_FALSE(solved.evaluation.candidate);
}

TEST_F(NodeTest, LocalPoint)
{
    for (const bool presolve : kPresolve)
    {
        SCOPED_TRACE(presolve);
        Rig rig(built(ring(bowl(), 50.0)), {.presolve = presolve});
        const NodeResult solved = rig.solve(kFixed, kFixed);
        EXPECT_EQ(solved.evaluation.outcome, Outcome::Infeasible);
        EXPECT_FALSE(solved.evaluation.proved);
        EXPECT_FALSE(solved.evaluation.candidate);
    }
}

TEST_F(NodeTest, Maximum)
{
    Rig rig(built(flipped()));
    expect_dual(rig, kLower, kUpper);
    expect_dual(rig, kRaised, kUpper);
}

TEST_F(NodeTest, Presolve)
{
    for (const bool presolve : kPresolve)
    {
        SCOPED_TRACE(presolve);
        Rig rig(built(bowl()), {.presolve = presolve});
        expect_dual(rig, kRaised, kUpper);
    }
}

TEST_F(NodeTest, Candidate)
{
    Rig rig(built(bowl()));
    const NodeResult solved = rig.solve(kFixed, kFixedTop);
    ASSERT_EQ(solved.evaluation.outcome, Outcome::Bounded);
    const std::optional<Candidate> candidate = rig.node.round();
    ASSERT_TRUE(candidate);
    EXPECT_TRUE(candidate->converged);
    const Real objective = rig.problem.objective(rig.node.settled().x);
    EXPECT_TRUE(identical(candidate->objective, objective));
}

TEST_F(NodeTest, Settled)
{
    Rig rig(built(tied()));
    const biyos::tree::Box whole = rig.node.box().value();
    const NodeResult solved = rig.solve(whole.lower(), whole.upper());
    const std::optional<Candidate> candidate = rig.node.round();
    ASSERT_TRUE(candidate);
    ASSERT_TRUE(solved.point);
    ASSERT_EQ(rig.node.settled().x.size(), 2U);
    EXPECT_FALSE(rig.tolerances.satisfies_lower(sum(*solved.point), 1.0));
    EXPECT_TRUE(rig.tolerances.satisfies_lower(sum(rig.node.settled().x), 1.0));
    const Real objective = rig.problem.objective(rig.node.settled().x);
    EXPECT_TRUE(identical(candidate->objective, objective));
    EXPECT_FALSE(identical(rig.problem.objective(*solved.point), objective));
}

TEST_F(NodeTest, Beyond)
{
    biyos::Model model = biyos::test::joined(kWide);
    model.set_variables(std::array<biyos::Index, 1>{0},
                        std::array{biyos::test::integer(0.0, kWide)});
    Rig rig(std::move(model));
    const biyos::tree::Box whole = rig.node.box().value();
    const NodeResult solved = rig.solve(whole.lower(), whole.upper());
    const std::optional<Candidate> candidate = rig.node.round();
    ASSERT_TRUE(solved.point);
    EXPECT_TRUE(identical((*solved.point)[0], kWide));
    EXPECT_FALSE(candidate);
}

TEST_F(NodeTest, Unconverged)
{
    Rig rig(built(bowl()), {.limit = 1});
    const NodeResult solved = rig.solve(kFixed, kFixedTop);
    ASSERT_EQ(solved.evaluation.outcome, Outcome::Bounded);
    const std::optional<Candidate> candidate = rig.node.round();
    ASSERT_TRUE(candidate);
    EXPECT_FALSE(candidate->converged);
}

TEST_F(NodeTest, Violated)
{
    const Mixed mixed = floored();
    Rig rig(built(mixed), {.limit = 1});
    const NodeResult solved = rig.solve(kFixed, kFixedTop);
    const std::optional<Candidate> candidate = rig.node.round();
    ASSERT_EQ(solved.evaluation.outcome, Outcome::Bounded);
    ASSERT_TRUE(solved.point);
    const Mixed::Row &sides = mixed.rows[0];
    const Real row = (*solved.point)[0] + (*solved.point)[1];
    ASSERT_FALSE(rig.tolerances.satisfies(row, sides.lower, sides.upper, {}));
    EXPECT_FALSE(candidate);
}

TEST_F(NodeTest, Fractional)
{
    Rig rig(built(bowl()));
    const NodeResult solved = rig.solve(kLower, kUpper);
    ASSERT_EQ(solved.evaluation.outcome, Outcome::Bounded);
    EXPECT_FALSE(rig.node.round());
    EXPECT_TRUE(std::ranges::none_of(rig.tree.nodes(), settling));
}

TEST_F(NodeTest, Crossed)
{
    Rig rig(built(bowl()));
    const auto solved = [&] { static_cast<void>(rig.solve(kCorner, kFixedTop)); };
    EXPECT_EQ(failure(solved, ErrorKind::Internal),
              "internal error: solver: node box with a lower side above its upper side");
}

TEST_F(NodeTest, SignedZero)
{
    const Side lower{0.0, kLower[1]};
    const Side upper{-0.0, kUpper[1]};
    for (const bool presolve : kPresolve)
    {
        SCOPED_TRACE(presolve);
        Rig rig(built(bowl()), {.presolve = presolve});
        const NodeResult solved = rig.solve(lower, upper);
        const std::optional<Candidate> candidate = rig.node.round();
        expect_valid(rig, solved, {0.0, lower[1]}, {0.0, upper[1]});
        EXPECT_TRUE(solved.evaluation.proved);
        ASSERT_TRUE(candidate);
        EXPECT_TRUE(candidate->converged);
    }
}

TEST_F(NodeTest, Unsolved)
{
    Rig rig(built(bowl()));
    const auto rounded = [&] { static_cast<void>(rig.node.round()); };
    EXPECT_EQ(failure(rounded, ErrorKind::Internal),
              "internal error: solver: rounding without a node point");
}

TEST_F(NodeTest, Length)
{
    Rig rig(built(bowl()));
    const std::vector<Real> short_side{0.0};
    const auto solved = [&] { static_cast<void>(rig.solve(short_side, short_side)); };
    EXPECT_EQ(failure(solved, ErrorKind::Internal),
              "internal error: solver: node box of the wrong length");
}

TEST_F(NodeTest, Clamped)
{
    for (const bool presolve : kPresolve)
    {
        SCOPED_TRACE(presolve);
        Rig rig(built(pushed()), {.presolve = presolve});
        const NodeResult solved = rig.solve(kLower, kUpper);
        const std::optional<Candidate> candidate = rig.node.round();
        ASSERT_TRUE(solved.point);
        for (std::size_t j = 0; j < kLower.size(); ++j)
        {
            EXPECT_FALSE(biyos::precedes((*solved.point)[j], kLower[j]));
            EXPECT_FALSE(biyos::precedes(kUpper[j], (*solved.point)[j]));
        }
        ASSERT_TRUE(candidate);
        EXPECT_TRUE(std::ranges::equal(rig.node.settled().x, *solved.point, identical));
        const Real objective = rig.problem.objective(rig.node.settled().x);
        EXPECT_TRUE(identical(candidate->objective, objective));
    }
}

TEST_F(NodeTest, Lifted)
{
    Rig rig(biyos::test::paired({}));
    const biyos::tree::Box whole = rig.node.box().value();
    const NodeResult solved = rig.solve(whole.lower(), whole.upper());
    ASSERT_GT(rig.problem.shape().variables, rig.model.n_variables());
    ASSERT_TRUE(solved.point);
    EXPECT_EQ(solved.point->size(), static_cast<std::size_t>(rig.model.n_variables()));
}

TEST_F(NodeTest, Narrowed)
{
    expect_held(-1.0, 1.0, biyos::kInfinity, 4.0);
    expect_held(2.0, 0.0, 1.0, 1.0);
}

TEST_F(NodeTest, Interrupted)
{
    Rig rig(built(bowl()));
    rig.env.interrupt().request();
    const NodeResult solved = rig.solve(kLower, kUpper);
    EXPECT_EQ(solved.iterations, 0);
    EXPECT_NE(solved.evaluation.outcome, Outcome::Infeasible);
}

TEST_F(NodeTest, Late)
{
    Rig rig(built(bowl()), {.time = 0.0});
    const NodeResult solved = rig.solve(kLower, kUpper);
    EXPECT_EQ(solved.iterations, 0);
    EXPECT_NE(solved.evaluation.outcome, Outcome::Infeasible);
}

TEST_F(NodeTest, Timed)
{
    Rig rig(built(bowl()));
    rig.solve(kLower, kUpper);
    rig.solve(kRaised, kUpper);
    std::int64_t nodes = 0;
    std::int64_t iterations = 0;
    for (std::size_t at = 0; at < rig.tree.nodes().size(); ++at)
    {
        const TimingTree::Node &timed = rig.tree.nodes()[at];
        nodes += timed.name == "node" ? timed.count : 0;
        if (timed.name == "iteration")
        {
            EXPECT_TRUE(under(rig.tree, at, "node"));
            iterations += timed.count;
        }
    }
    EXPECT_EQ(nodes, 2);
    EXPECT_GT(iterations, 0);
}
