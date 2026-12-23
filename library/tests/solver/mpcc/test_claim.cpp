#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/stopping/convergence/complements.hpp"
#include "core/stopping/stopping.hpp"
#include "model/model.hpp"
#include "solver/mpcc/claim.hpp"

#include <gtest/gtest.h>

#include <optional>

namespace
{

using biyos::Complement;
using biyos::kInfinity;
using biyos::Real;
using biyos::solver::mpcc::corners_of;
using biyos::stopping::Case;
using biyos::stopping::Corners;
using biyos::stopping::Duals;

constexpr Duals kDuals{.a = 2.0, .b = -3.0};

Complement between(Real lower, Real upper)
{
    return {.function = 0, .lower = lower, .upper = upper, .multiplier = 1};
}

void expect_duals(const std::optional<Duals> &duals, Real a, Real b)
{
    ASSERT_TRUE(duals);
    EXPECT_EQ(duals->a, a);
    EXPECT_EQ(duals->b, b);
}

}

TEST(ClaimTest, Lower)
{
    const Corners corners = corners_of(between(0.0, 1.0), Case::Lower, kDuals);
    expect_duals(corners.lower, 2.0, -3.0);
    EXPECT_FALSE(corners.upper);
    EXPECT_FALSE(corners.vanishing);
}

TEST(ClaimTest, Upper)
{
    const Corners corners = corners_of(between(0.0, 1.0), Case::Upper, kDuals);
    EXPECT_FALSE(corners.lower);
    expect_duals(corners.upper, -2.0, 3.0);
    EXPECT_FALSE(corners.vanishing);
}

TEST(ClaimTest, Both)
{
    const Corners corners = corners_of(between(0.0, 1.0), Case::Both, kDuals);
    expect_duals(corners.lower, 2.0, -3.0);
    expect_duals(corners.upper, -2.0, 3.0);
    EXPECT_FALSE(corners.vanishing);
}

TEST(ClaimTest, Left)
{
    const Corners corners = corners_of(between(0.0, 1.0), Case::Left, kDuals);
    expect_duals(corners.lower, 2.0, -3.0);
    EXPECT_FALSE(corners.upper);
    EXPECT_EQ(corners.vanishing, -3.0);
}

TEST(ClaimTest, Right)
{
    const Corners corners = corners_of(between(0.0, 1.0), Case::Right, kDuals);
    EXPECT_FALSE(corners.lower);
    expect_duals(corners.upper, -2.0, 3.0);
    EXPECT_EQ(corners.vanishing, -3.0);
}

TEST(ClaimTest, Middle)
{
    const Corners box = corners_of(between(0.0, 1.0), Case::Middle, kDuals);
    expect_duals(box.lower, 2.0, -3.0);
    expect_duals(box.upper, -2.0, 3.0);
    EXPECT_EQ(box.vanishing, 2.0);
    const Corners above = corners_of(between(0.0, kInfinity), Case::Middle, kDuals);
    expect_duals(above.lower, 2.0, -3.0);
    EXPECT_FALSE(above.upper);
    const Corners below = corners_of(between(-kInfinity, 1.0), Case::Middle, kDuals);
    EXPECT_FALSE(below.lower);
    expect_duals(below.upper, -2.0, 3.0);
}
