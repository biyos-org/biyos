#include "biyos/biyos.h"
#include "bound.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/result.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>

namespace
{

using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::solver::Point;
using biyos::solver::nlp::Bound;
using biyos::solver::nlp::Estimate;
using biyos::solver::nlp::Region;
using biyos::test::continuous;
using biyos::test::Harness;
using biyos::test::ledge;

constexpr std::array kTrials{-2.0, -1.0, 0.0, 0.5, 1.0, 2.0, 10.0};
constexpr std::array kSmall{1e-6, 1e-9};
constexpr std::array kSlopes{1.0, 1e2, 1e3, 1e4, 1e6};
constexpr std::array kOrigin{0.0};
constexpr Real kBeyond = 1.000001002;
constexpr Real kBrim = 1e308;

Model brink(Real slope)
{
    Model model;
    model.add_variables(std::array{continuous(0.0, 1.0)});
    model.add_functions(
        std::array{0.0, 0.0},
        std::array<Offset, 3>{0, 1, 2},
        {{.variable = 0, .coefficient = 1.0}, {.variable = 0, .coefficient = slope}});
    model.add_constraints(
        std::array{biyos::Constraint{.function = 1, .lower = slope * kBeyond, .upper = kInfinity}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model warped()
{
    Model model;
    model.add_variables(std::array{continuous(0.0, 1.0)});
    model.add_functions(std::array{0.0, 0.0}, std::array<Offset, 3>{0, 0, 0}, {});
    const std::array x{model.add_variable_node(0)};
    const std::array root{model.add_node(BIYOS_OP_EXP, x, {})};
    model.attach_expressions(std::array<Index, 1>{1}, root);
    model.add_constraints(
        std::array{biyos::Constraint{.function = 1, .lower = -kInfinity, .upper = 0.0}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model brimming()
{
    Model model;
    const biyos::Variable fixed = continuous(1.0, 1.0);
    model.add_variables(std::array{fixed, fixed, fixed});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 0, 3},
                        {{.variable = 0, .coefficient = -kBrim},
                         {.variable = 1, .coefficient = -kBrim},
                         {.variable = 2, .coefficient = 1.5 * kBrim}});
    model.add_constraints(
        std::array{biyos::Constraint{.function = 1, .lower = -kBrim, .upper = kInfinity}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

TEST(InfeasibleTest, Ledge)
{
    Harness infeasible(ledge(2.0, 1.0));
    const Point restoration = infeasible.solve();
    EXPECT_TRUE(infeasible.infeasible(restoration.x, restoration.rows));
    Harness feasible(ledge(2.0, 3.0));
    const Point point = feasible.solve();
    EXPECT_FALSE(feasible.infeasible(point.x, point.rows));
    for (const Real y : kTrials)
    {
        SCOPED_TRACE(y);
        EXPECT_FALSE(feasible.infeasible(point.x, std::array{y}));
    }
}

TEST(InfeasibleTest, Reuse)
{
    Harness harness(ledge(2.0, 1.0));
    const Point point = harness.solve();
    Bound bound = harness.bound(harness.proved());
    for (const Real y : kTrials)
    {
        SCOPED_TRACE(y);
        const std::array rows{y};
        const Bound::Node node = harness.node(point.x, rows);
        static_cast<void>(bound.estimate(node, harness.timing));
        EXPECT_EQ(bound.refutation(node, harness.timing).has_value(), y > 0.0);
    }
}

TEST(InfeasibleTest, Unproved)
{
    for (const Region region : {Region::Accepted, Region::Exact})
    {
        Harness harness(ledge(2.0, 1.0), region);
        Bound bound = harness.bound(harness.proved());
        const std::array x{1.0};
        const std::array rows{1.0};
        const Bound::Node node = harness.node(x, rows);
        harness.sides.front() = {.lower = true, .upper = false};
        EXPECT_TRUE(bound.refutation(node, harness.timing));
        harness.sides.front() = {.lower = false, .upper = true};
        EXPECT_FALSE(bound.refutation(node, harness.timing));
        static_cast<void>(bound.estimate(node, harness.timing));
        EXPECT_FALSE(bound.refutation(node, harness.timing));
    }
}

TEST(InfeasibleTest, Open)
{
    Harness harness(ledge(1.0, kInfinity));
    for (const Real y : kSmall)
    {
        SCOPED_TRACE(y);
        EXPECT_FALSE(harness.infeasible(kOrigin, std::array{y}));
    }
}

TEST(InfeasibleTest, Accepted)
{
    for (const Real slope : kSlopes)
    {
        SCOPED_TRACE(slope);
        Harness harness(brink(slope));
        const Point point = harness.solve();
        EXPECT_FALSE(harness.infeasible(point.x, point.rows));
        for (const Real y : kTrials)
        {
            SCOPED_TRACE(y);
            EXPECT_FALSE(harness.infeasible(point.x, std::array{y}));
        }
    }
}

TEST(InfeasibleTest, Exact)
{
    for (const Real slope : kSlopes)
    {
        SCOPED_TRACE(slope);
        Harness harness(brink(slope), Region::Exact);
        const std::array x{1.0};
        EXPECT_TRUE(harness.infeasible(x, std::array{1.0 / slope}));
    }
}

TEST(InfeasibleTest, Silent)
{
    Harness harness(biyos::test::steep(0), Region::Exact);
    Bound bound = harness.bound(harness.proved());
    const std::array x{biyos::test::kDistant};
    const std::array rows{0.0, -1.0};
    const Bound::Node node = harness.node(x, rows);
    EXPECT_EQ(bound.estimate(node, harness.timing).value, -kInfinity);
    EXPECT_TRUE(bound.refutation(node, harness.timing));
}

TEST(InfeasibleTest, Nonlinear)
{
    Harness harness(warped());
    const std::array rows{-1.0};
    EXPECT_GT(harness.estimate(kOrigin, rows).value, 0.0);
    EXPECT_TRUE(harness.infeasible(kOrigin, rows));
    EXPECT_TRUE(harness.estimate(kOrigin, rows).proved);
    EXPECT_TRUE(harness.estimate(kOrigin, std::array{0.0}).proved);
    Harness exact(warped(), Region::Exact);
    EXPECT_TRUE(exact.infeasible(kOrigin, rows));
    EXPECT_TRUE(exact.estimate(kOrigin, rows).proved);
}

TEST(InfeasibleTest, Empty)
{
    Harness harness(Model{}, Region::Exact);
    EXPECT_FALSE(harness.infeasible({}, {}));
}

TEST(InfeasibleTest, Overflow)
{
    Harness harness(brimming(), Region::Exact);
    const std::array x{1.0, 1.0, 1.0};
    const std::array rows{0x1p-10};
    const Estimate alone = harness.estimate(x, std::array{0.0});
    EXPECT_TRUE(std::isfinite(alone.value));
    EXPECT_TRUE(identical(harness.estimate(x, rows).value, alone.value));
    EXPECT_FALSE(harness.infeasible(x, rows));
}

}
