#include "biyos/biyos.h"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "mixed.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "rig.hpp"
#include "solver/search/node.hpp"
#include "timed.hpp"
#include "tree/search.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Index;
using biyos::kExactBand;
using biyos::kInfinity;
using biyos::Model;
using biyos::Real;
using biyos::TimingTree;
using biyos::solver::search::NodeResult;
using biyos::test::built;
using biyos::test::continuous;
using biyos::test::integer;
using biyos::test::Mixed;
using biyos::test::Rig;
using biyos::test::under;
using biyos::tree::Outcome;

using Side = std::array<Real, 2>;

constexpr Side kLower{0.0, 0.0};
constexpr Side kUpper{10.0, 10.0};
constexpr Side kBelow{2.0, 10.0};
constexpr Side kReached{3.0, 0.0};
constexpr Side kPast{5.0, 0.0};
constexpr Side kApart{1.0, 10.0};
constexpr Side kFloor{1.0, 1.0};
constexpr Side kCeiling{5.0, 5.5};
constexpr std::array kPresolve{true, false};
constexpr Real kSlope = 1e-4;
constexpr Real kExact = 2.995;
constexpr Real kMiss = 5e-7;
constexpr Real kNear = 1e-4;
constexpr Real kCap = 2.5;

Mixed slanted()
{
    return {.columns = {integer(0.0, 10.0), continuous(0.0, 10.0)},
            .linear = {1.0, -1000.0},
            .squares = {},
            .rows = {{.linear = {kSlope, kSlope},
                      .squares = {},
                      .lower = -kInfinity,
                      .upper = kSlope * kExact}},
            .sense = biyos::ObjectiveSense::Maximize};
}

Mixed curved()
{
    Mixed mixed = slanted();
    mixed.linear = {-1.0, 1000.0};
    mixed.sense = biyos::ObjectiveSense::Minimize;
    mixed.rows.push_back(
        {.linear = {0.0, 0.0}, .squares = {1.0, 1.0}, .lower = -kInfinity, .upper = 1e3});
    return mixed;
}

Mixed crossing()
{
    return {.columns = {integer(0.0, 10.0), continuous(0.0, 10.0)},
            .linear = {1.0, 0.0},
            .squares = {},
            .rows = {
                {.linear = {1.0, 1.0}, .squares = {}, .lower = 5.0 + kMiss, .upper = kInfinity},
                {.linear = {-1.0, 1.0}, .squares = {}, .lower = -kInfinity, .upper = 1.0 - kMiss}}};
}

Mixed circles()
{
    return {
        .columns = {integer(1.0, 5.0), continuous(1.0, 5.5)},
        .linear = {1.0, 0.0},
        .squares = {},
        .rows = {
            {.linear = {4.0, 8.0}, .squares = {-1.0, -1.0}, .lower = -kInfinity, .upper = 16.0},
            {.linear = {-6.0, -6.0}, .squares = {1.0, 1.0}, .lower = -kInfinity, .upper = -14.0}}};
}

Model capped()
{
    const Mixed mixed{
        .columns = {integer(0.0, 10.0), continuous(0.0, 10.0)},
        .linear = {-2.0, -1.0},
        .squares = {},
        .rows = {{.linear = {1.0, 1.0}, .squares = {}, .lower = -kInfinity, .upper = 8.0},
                 {.linear = {}, .squares = {}, .lower = -kInfinity, .upper = std::exp(kCap)}}};
    Model model = built(mixed);
    const std::array x{model.add_variable_node(0)};
    const std::array power{model.add_node(BIYOS_OP_EXP, x, {})};
    model.attach_expressions(std::array<Index, 1>{2}, power);
    return model;
}

std::int64_t spans(const TimingTree &tree, const std::string &name)
{
    std::int64_t opened = 0;
    for (const TimingTree::Node &timed : tree.nodes())
    {
        opened += timed.name == name ? timed.count : 0;
    }
    return opened;
}

}

TEST(ExactTest, Above)
{
    for (const Mixed &mixed : {slanted(), curved()})
    {
        for (const bool presolve : kPresolve)
        {
            SCOPED_TRACE(presolve);
            Rig rig(built(mixed), {.presolve = presolve});
            const NodeResult solved = rig.solve(kLower, kUpper);
            ASSERT_TRUE(solved.evaluation.proved);
            const Real exact = rig.node.exact(rig.timing);
            EXPECT_LT(solved.evaluation.bound, -3.0);
            EXPECT_GT(exact, solved.evaluation.bound);
            EXPECT_LE(exact, -kExact);
            EXPECT_NEAR(exact, -kExact, 1e-4);
        }
    }
}

TEST(ExactTest, Box)
{
    for (const bool presolve : kPresolve)
    {
        SCOPED_TRACE(presolve);
        Rig rig(built(slanted()), {.presolve = presolve});
        rig.solve(kLower, kBelow);
        const Real below = rig.node.exact(rig.timing);
        EXPECT_LE(below, -2.0);
        EXPECT_NEAR(below, -2.0, 1e-4);
        const NodeResult reached = rig.solve(kReached, kUpper);
        EXPECT_NE(reached.evaluation.outcome, Outcome::Infeasible);
        EXPECT_EQ(rig.node.exact(rig.timing), kInfinity);
        const NodeResult past = rig.solve(kPast, kUpper);
        EXPECT_EQ(past.evaluation.outcome, Outcome::Infeasible);
        EXPECT_EQ(rig.node.exact(rig.timing), kInfinity);
    }
}

TEST(ExactTest, Together)
{
    for (const bool presolve : kPresolve)
    {
        SCOPED_TRACE(presolve);
        Rig rig(built(crossing()), {.presolve = presolve});
        rig.solve(kLower, kUpper);
        EXPECT_EQ(rig.node.exact(rig.timing), 3.0);
        const NodeResult touched = rig.solve(kLower, kBelow);
        EXPECT_NE(touched.evaluation.outcome, Outcome::Infeasible);
        EXPECT_EQ(rig.node.exact(rig.timing), kInfinity);
        const NodeResult apart = rig.solve(kLower, kApart);
        EXPECT_EQ(apart.evaluation.outcome, Outcome::Infeasible);
        EXPECT_EQ(rig.node.exact(rig.timing), kInfinity);
    }
}

TEST(ExactTest, Unsolved)
{
    Rig rig(built(slanted()));
    EXPECT_EQ(rig.node.exact(rig.timing), -kInfinity);
    Mixed empty = slanted();
    empty.columns[0].lower = 3.0;
    Rig vacant(built(empty));
    EXPECT_EQ(vacant.node.exact(vacant.timing), kInfinity);
}

TEST(ExactTest, Nonconvex)
{
    Mixed mixed = slanted();
    mixed.squares = {1.0, 1.0};
    Rig rig(built(mixed));
    const NodeResult solved = rig.solve(kLower, kUpper);
    EXPECT_FALSE(solved.evaluation.proved);
    EXPECT_EQ(rig.node.exact(rig.timing), -kInfinity);
    rig.solve(kReached, kUpper);
    EXPECT_EQ(rig.node.exact(rig.timing), kInfinity);
}

TEST(ExactTest, Same)
{
    Rig rig(built(slanted()), {.feasibility = kExactBand});
    const NodeResult solved = rig.solve(kLower, kUpper);
    ASSERT_TRUE(solved.evaluation.proved);
    const Real exact = rig.node.exact(rig.timing);
    EXPECT_LE(exact, -kExact);
    EXPECT_NEAR(exact, solved.evaluation.bound, kNear);
}

TEST(ExactTest, Relative)
{
    Rig rig(built(slanted()), {.feasibility = Band{.absolute = 0.0, .relative = 1e-6}});
    const NodeResult solved = rig.solve(kLower, kUpper);
    ASSERT_TRUE(solved.evaluation.proved);
    EXPECT_LT(solved.evaluation.bound, -3.0);
    const Real exact = rig.node.exact(rig.timing);
    EXPECT_LE(exact, -kExact);
    EXPECT_NEAR(exact, -kExact, kNear);
}

TEST(ExactTest, Uncovered)
{
    for (const bool presolve : kPresolve)
    {
        SCOPED_TRACE(presolve);
        Rig rig(capped(), {.presolve = presolve, .feasibility = kExactBand});
        const NodeResult solved = rig.solve(kLower, kUpper);
        EXPECT_TRUE(solved.evaluation.proved);
        EXPECT_NEAR(solved.evaluation.bound, -8.0 - kCap, kNear);
        const Real exact = rig.node.exact(rig.timing);
        EXPECT_LE(exact, -8.0 - kCap);
        EXPECT_NEAR(exact, -8.0 - kCap, kNear);
    }
}

TEST(ExactTest, Alone)
{
    Rig rig(built(circles()), {.feasibility = kExactBand});
    const NodeResult solved = rig.solve(kFloor, kCeiling);
    ASSERT_TRUE(solved.converged);
    EXPECT_FALSE(solved.evaluation.proved);
    EXPECT_GT(solved.evaluation.bound, 1.0);
    EXPECT_LT(solved.evaluation.exact, 0.0);
    EXPECT_NEAR(rig.node.exact(rig.timing), 1.0, kNear);
}

TEST(ExactTest, Timed)
{
    Rig rig(built(slanted()));
    rig.solve(kLower, kUpper);
    static_cast<void>(rig.node.exact(rig.timing));
    std::vector<std::string> names;
    for (std::size_t at = 0; at < rig.tree.nodes().size(); ++at)
    {
        if (under(rig.tree, at, "exact"))
        {
            names.emplace_back(rig.tree.nodes()[at].name);
        }
    }
    EXPECT_EQ(names, (std::vector<std::string>{"vacant", "bound"}));
    EXPECT_EQ(spans(rig.tree, "exact"), 1);
}
