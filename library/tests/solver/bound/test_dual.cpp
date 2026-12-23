#include "bound.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/options/options.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "relax/convexity.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/result.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace
{

using biyos::identical;
using biyos::Index;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Option;
using biyos::Real;
using biyos::ipm::Bounds;
using biyos::relax::Sides;
using biyos::solver::Point;
using biyos::solver::nlp::Estimate;
using biyos::solver::nlp::Proved;
using biyos::solver::nlp::Region;
using biyos::test::Harness;
using biyos::test::kDistant;
using biyos::test::kOptimum;
using biyos::test::kPrices;
using biyos::test::kVertex;
using biyos::test::lp;

constexpr std::array kShifts{-0.75, -0.1, 0.1, 0.4, 2.0};
constexpr Sides kLower{.lower = true, .upper = false};
constexpr Sides kUpper{.lower = false, .upper = true};
constexpr std::array kLoose{1e-2};

Model loose()
{
    Model model = lp();
    model.set_tolerances(biyos::Family::Constraint, std::array<Index, 1>{0}, kLoose, kLoose);
    return model;
}

TEST(DualTest, Exact)
{
    Harness harness(lp(), Region::Exact);
    const Estimate estimate = harness.estimate(kVertex, kPrices);
    EXPECT_TRUE(estimate.proved);
    EXPECT_LT(estimate.value, kOptimum);
    EXPECT_TRUE(harness.tolerances.compares_equal(estimate.value, kOptimum));
}

TEST(DualTest, Accepted)
{
    Harness harness(lp());
    const Real widened = kOptimum - harness.widening(kPrices);
    const Estimate estimate = harness.estimate(kVertex, kPrices);
    EXPECT_TRUE(estimate.proved);
    EXPECT_LT(estimate.value, widened);
    EXPECT_TRUE(harness.tolerances.compares_equal(estimate.value, widened));
}

TEST(DualTest, Allowance)
{
    for (const Model &model : {lp(), loose()})
    {
        Harness harness(model);
        const Bounds rows = harness.problem.row_bounds();
        const Real allowance = harness.tolerances.allowance(rows.upper[0], rows.own[0]);
        const std::array violating{1.0 + allowance / 4.0, 3.0 + allowance / 4.0};
        ASSERT_TRUE(harness.feasible(violating));
        const Estimate estimate = harness.estimate(kVertex, kPrices);
        EXPECT_LT(estimate.value, harness.problem.objective(violating));
    }
}

TEST(DualTest, Solved)
{
    Harness harness(lp(), Region::Exact);
    const Point point = harness.solve();
    const Estimate estimate = harness.estimate(point.x, point.rows);
    EXPECT_TRUE(estimate.proved);
    EXPECT_LE(estimate.value, kOptimum);
    EXPECT_LE(harness.problem.objective(point.x) - estimate.value,
              harness.shortfall(point) + harness.gap(kOptimum));
}

TEST(DualTest, Perturbed)
{
    Harness harness(lp(), Region::Exact);
    for (const Real shift : kShifts)
    {
        SCOPED_TRACE(shift);
        const std::array rows{kPrices[0] + shift, kPrices[1] - shift};
        const std::array x{kVertex[0] + shift, kVertex[1] - shift};
        const Estimate estimate = harness.estimate(x, rows);
        EXPECT_TRUE(estimate.proved);
        EXPECT_LE(estimate.value, kOptimum);
    }
}

TEST(DualTest, Early)
{
    Harness harness(lp(), Region::Exact);
    const Real tight = harness.estimate(kVertex, kPrices).value;
    harness.env.options().set_int(Option::IterationLimit, 2);
    const Point early = harness.solve();
    const Estimate estimate = harness.estimate(early.x, early.rows);
    EXPECT_TRUE(estimate.proved);
    EXPECT_LE(estimate.value, kOptimum);
    EXPECT_LT(estimate.value, tight);
}

TEST(DualTest, Sign)
{
    Harness harness(lp(), Region::Exact);
    for (std::size_t i = 0; i < kPrices.size(); ++i)
    {
        SCOPED_TRACE(i);
        std::array flipped = kPrices;
        std::array zeroed = kPrices;
        flipped[i] = -flipped[i];
        zeroed[i] = 0.0;
        const Real projected = harness.estimate(kVertex, flipped).value;
        EXPECT_TRUE(identical(projected, harness.estimate(kVertex, zeroed).value));
        EXPECT_LE(projected, kOptimum);
    }
}

TEST(DualTest, Unproved)
{
    Harness harness(lp(), Region::Exact);
    for (std::size_t i = 0; i < kPrices.size(); ++i)
    {
        SCOPED_TRACE(i);
        const Proved flags = harness.proved();
        harness.sides[i] = kPrices[i] < 0.0 ? kLower : kUpper;
        std::array zeroed = kPrices;
        zeroed[i] = 0.0;
        const Estimate dropped = harness.estimate(flags, kVertex, kPrices);
        EXPECT_TRUE(dropped.proved);
        EXPECT_TRUE(identical(dropped.value, harness.estimate(kVertex, zeroed).value));
        EXPECT_LE(dropped.value, kOptimum);
    }
}

TEST(DualTest, Silent)
{
    Harness harness(biyos::test::steep(1), Region::Exact);
    const std::array x{kDistant};
    const Estimate estimate = harness.estimate(x, std::array{0.0, 0.0});
    EXPECT_TRUE(estimate.proved);
    EXPECT_LT(estimate.value, kDistant);
    EXPECT_TRUE(harness.tolerances.compares_equal(estimate.value, kDistant));
}

TEST(DualTest, Objective)
{
    Harness harness(lp(), Region::Exact);
    EXPECT_FALSE(harness.estimate(harness.proved(false), kVertex, kPrices).proved);
}

TEST(DualTest, Maximise)
{
    Harness minimised(lp(), Region::Exact);
    Harness maximised(lp(ObjectiveSense::Maximize), Region::Exact);
    const Estimate lower = minimised.estimate(kVertex, kPrices);
    const Estimate upper = maximised.estimate(kVertex, kPrices);
    EXPECT_TRUE(upper.proved);
    EXPECT_TRUE(identical(upper.value, -lower.value));
}

}
