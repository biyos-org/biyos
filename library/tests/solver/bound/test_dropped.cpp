#include "biyos/biyos.h"
#include "bound.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "relax/convexity.hpp"
#include "solver/nlp/bound.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>
#include <span>

namespace
{

using biyos::Constraint;
using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::relax::Sides;
using biyos::solver::nlp::Estimate;
using biyos::solver::nlp::Proved;
using biyos::solver::nlp::Region;
using biyos::test::continuous;
using biyos::test::Harness;
using biyos::test::kOptimum;
using biyos::test::kPrices;
using biyos::test::kVertex;
using biyos::test::lp;

constexpr Real kAlone = -13.0;
constexpr Real kSteep = -23.0;
constexpr Real kCapped = -8.0;
constexpr Real kSmall = -0.1;
constexpr Real kNotNumber = std::numeric_limits<Real>::quiet_NaN();
constexpr Sides kNeither{.lower = false, .upper = false};
constexpr std::array kPrice{-1.5, 4.0};

Model capped(Real lower)
{
    Model model = lp();
    model.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
    const std::array x{model.add_variable_node(0)};
    const std::array power{model.add_node(BIYOS_OP_EXP, x, {})};
    model.attach_expressions(std::array<Index, 1>{3}, power);
    model.add_constraints(
        std::array{Constraint{.function = 3, .lower = -kInfinity, .upper = 10.0},
                   Constraint{.function = 1, .lower = lower, .upper = kInfinity}});
    return model;
}

Model drain()
{
    Model model;
    model.add_variables(std::array{continuous(1.0, 2.0), continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 2},
                        {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}});
    model.add_constraints(std::array{Constraint{.function = 0, .lower = -kInfinity, .upper = 2.0},
                                     Constraint{.function = 1, .lower = -kInfinity, .upper = 1.0}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Estimate refused(Harness &harness, std::span<const Real> x, std::span<const Real> rows)
{
    const Proved flags = harness.proved();
    harness.sides.front() = kNeither;
    return harness.estimate(flags, x, rows);
}

void expect_tight(const Harness &harness, const Estimate &estimate, Real expected)
{
    EXPECT_TRUE(estimate.proved);
    EXPECT_LT(estimate.value, expected);
    EXPECT_TRUE(harness.tolerances.compares_equal(estimate.value, expected));
}

TEST(DroppedTest, Alone)
{
    Harness harness(lp(), Region::Exact);
    expect_tight(harness, harness.estimate(kVertex, std::array{0.0, kPrice[1]}), kSteep);
    expect_tight(harness, refused(harness, kVertex, kPrice), kAlone);
    Harness maximised(lp(ObjectiveSense::Maximize), Region::Exact);
    const Estimate upper = refused(maximised, kVertex, kPrice);
    EXPECT_TRUE(identical(upper.value, -refused(harness, kVertex, kPrice).value));
}

TEST(DroppedTest, Tighter)
{
    Harness harness(lp(), Region::Exact);
    const Proved flags = harness.proved();
    harness.sides.back() = kNeither;
    const Real kept = harness.estimate(flags, kVertex, kPrices).value;
    EXPECT_GT(kept, kAlone);
    EXPECT_TRUE(identical(kept, harness.estimate(kVertex, std::array{kPrices[0], 0.0}).value));
}

TEST(DroppedTest, Open)
{
    Harness harness(drain(), Region::Exact);
    const std::array x{1.0, 0.0};
    const std::array rows{-1.0, -1.0};
    EXPECT_EQ(harness.estimate(x, std::array{0.0, -1.0}).value, -kInfinity);
    const Estimate estimate = refused(harness, x, rows);
    EXPECT_TRUE(estimate.proved);
    EXPECT_EQ(estimate.dropped.columns, 0);
    EXPECT_LE(estimate.value, 1.0);
    EXPECT_GE(estimate.value, 1.0 - harness.gap(1.0));
}

TEST(DroppedTest, Broken)
{
    Harness harness(lp(), Region::Exact);
    expect_tight(harness, harness.estimate(kVertex, std::array{kNotNumber, kPrice[1]}), kAlone);
    expect_tight(harness, refused(harness, kVertex, std::array{-1.0, kInfinity}), kAlone);
    EXPECT_EQ(harness.estimate(kVertex, std::array{0.0, kInfinity}).value, -kInfinity);
}

TEST(DroppedTest, Uncovered)
{
    Harness harness(capped(-kInfinity), Region::Exact);
    const std::array rows{-2.0, 0.0, kSmall, 0.0};
    const Estimate estimate = harness.estimate(kVertex, rows);
    expect_tight(harness, estimate, kCapped);
    const std::array linear{-2.0, 0.0, 0.0, 0.0};
    EXPECT_TRUE(identical(estimate.value, harness.estimate(kVertex, linear).value));
    const std::array steep{0.0, kPrice[1], kSmall, 0.0};
    expect_tight(harness, harness.estimate(kVertex, steep), kAlone);
    EXPECT_FALSE(harness.estimate(harness.proved(false), kVertex, rows).proved);
}

TEST(DroppedTest, Accepted)
{
    Harness harness(capped(-kInfinity));
    const std::array rows{-2.0, 0.0, kSmall, 0.0};
    const Estimate estimate = harness.estimate(kVertex, rows);
    EXPECT_TRUE(estimate.proved);
    EXPECT_TRUE(std::isfinite(estimate.value));
    EXPECT_LE(estimate.value, kOptimum);
    const std::array mixed{kPrice[0], 1.0, kSmall, 0.0};
    EXPECT_TRUE(refused(harness, kVertex, mixed).proved);
    Harness linear(lp());
    const Estimate kept = linear.estimate(kVertex, std::array{0.0, kPrice[1]});
    EXPECT_LT(kept.value, kAlone);
    EXPECT_TRUE(identical(refused(linear, kVertex, kPrice).value, kept.value));
}

TEST(DroppedTest, Rows)
{
    Harness harness(lp());
    EXPECT_EQ(harness.estimate(kVertex, kPrices).dropped.rows, 0);
    EXPECT_EQ(refused(harness, kVertex, kPrices).dropped.rows, 1);
    EXPECT_EQ(refused(harness, kVertex, std::array{0.0, kPrices[1]}).dropped.rows, 0);
    EXPECT_EQ(refused(harness, kVertex, std::array{kPrice[1], kPrices[1]}).dropped.rows, 0);
}

TEST(DroppedTest, Infeasible)
{
    Harness harness(capped(9.0));
    EXPECT_TRUE(harness.infeasible(kVertex, std::array{0.0, 0.0, 0.0, 1.0}));
    EXPECT_TRUE(harness.infeasible(kVertex, std::array{0.0, 0.0, kSmall, 1.0}));
    EXPECT_FALSE(harness.infeasible(kVertex, std::array{0.0, 0.0, kSmall, 0.0}));
}

}
