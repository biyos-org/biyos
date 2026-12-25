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
#include <span>

namespace
{

using biyos::Constraint;
using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::Offset;
using biyos::Real;
using biyos::relax::Sides;
using biyos::solver::nlp::Estimate;
using biyos::solver::nlp::Proved;
using biyos::solver::nlp::Region;
using biyos::test::Harness;
using biyos::test::kVertex;
using biyos::test::lp;

constexpr Real kCapped = -8.0;
constexpr Real kSmall = -0.1;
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

TEST(DroppedTest, Uncovered)
{
    Harness harness(capped(-kInfinity), Region::Exact);
    const std::array rows{-2.0, 0.0, kSmall, 0.0};
    const Estimate estimate = harness.estimate(kVertex, rows);
    expect_tight(harness, estimate, kCapped);
    const std::array linear{-2.0, 0.0, 0.0, 0.0};
    EXPECT_TRUE(identical(estimate.value, harness.estimate(kVertex, linear).value));
    EXPECT_FALSE(harness.estimate(harness.proved(false), kVertex, rows).proved);
}

TEST(DroppedTest, Accepted)
{
    Harness harness(capped(-kInfinity));
    const std::array rows{-2.0, 0.0, kSmall, 0.0};
    const Estimate estimate = harness.estimate(kVertex, rows);
    EXPECT_FALSE(estimate.proved);
    EXPECT_TRUE(std::isfinite(estimate.value));
    const std::array mixed{kPrice[0], 1.0, kSmall, 0.0};
    EXPECT_FALSE(refused(harness, kVertex, mixed).proved);
}

TEST(DroppedTest, Infeasible)
{
    Harness harness(capped(9.0));
    EXPECT_TRUE(harness.infeasible(kVertex, std::array{0.0, 0.0, 0.0, 1.0}));
    EXPECT_TRUE(harness.infeasible(kVertex, std::array{0.0, 0.0, kSmall, 1.0}));
    EXPECT_FALSE(harness.infeasible(kVertex, std::array{0.0, 0.0, kSmall, 0.0}));
}

}
