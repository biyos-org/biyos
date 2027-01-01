#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "ipm/form/relaxation.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>

namespace
{

using biyos::Band;
using biyos::Env;
using biyos::identical;
using biyos::kInfinity;
using biyos::kLargest;
using biyos::Lookup;
using biyos::Options;
using biyos::Real;
using biyos::Tolerances;
using biyos::ipm::loosen_lower;
using biyos::ipm::loosen_target;
using biyos::ipm::loosen_upper;
using biyos::ipm::Miss;
using biyos::ipm::relaxed_upper;
using biyos::ipm::tighten_lower;
using biyos::ipm::tighten_target;
using biyos::ipm::tighten_upper;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kBound = 4.0;
constexpr Real kAllowance = 1e-3;
constexpr Real kShare = 1e-5;
constexpr Band kOwn{.absolute = kAllowance, .relative = 0.0};
constexpr Band kStrict{.absolute = 0.0, .relative = 0.0};

Miss missed(Real distance)
{
    return {.value = kBound + distance, .bound = kBound, .own = kOwn};
}

class RelaxationTest : public testing::Test
{
  protected:
    void expect_held(Real held, const Miss &miss) const
    {
        Real side = held;
        EXPECT_FALSE(loosen_upper(side, miss, tolerances)) << miss.value;
        EXPECT_TRUE(identical(side, held)) << miss.value;
    }

    void expect_pinned(Real held, const Miss &miss) const
    {
        Real target = held;
        EXPECT_FALSE(loosen_target(target, miss, tolerances)) << miss.value;
        EXPECT_TRUE(identical(target, held)) << miss.value;
    }

    Env env;
    Options options{env};
    Tolerances tolerances{Lookup(options)};
    Real relaxed = relaxed_upper(kBound, kOwn, tolerances);
};

}

TEST_F(RelaxationTest, Missed)
{
    Real side = relaxed;
    EXPECT_TRUE(loosen_upper(side, missed(2e-4), tolerances));
    EXPECT_DOUBLE_EQ(side, kBound + 2e-4 + kShare);
    Real lower = -relaxed;
    const Miss below{.value = -kBound - 2e-4, .bound = -kBound, .own = kOwn};
    EXPECT_TRUE(loosen_lower(lower, below, tolerances));
    EXPECT_TRUE(identical(lower, -side));
}

TEST_F(RelaxationTest, Extent)
{
    Miss above = missed(2e-4);
    above.extent = {.lower = 0.0, .upper = kBound + 2e-4 + 0.5 * kShare};
    Real side = relaxed;
    EXPECT_TRUE(loosen_upper(side, above, tolerances));
    EXPECT_TRUE(identical(side, above.extent.upper));
    above.extent.upper = above.value;
    expect_held(relaxed, above);
    const Miss below{.value = -above.value,
                     .bound = -kBound,
                     .own = kOwn,
                     .extent = {.lower = -above.value, .upper = 0.0}};
    Real lower = -relaxed;
    EXPECT_FALSE(loosen_lower(lower, below, tolerances));
    EXPECT_TRUE(identical(lower, -relaxed));
}

TEST_F(RelaxationTest, Met)
{
    expect_held(relaxed, missed(-1.0));
    expect_held(relaxed, missed(0.0));
    expect_held(relaxed, missed(0.49 * kShare));
}

TEST_F(RelaxationTest, Near)
{
    for (const Real distance : {0.51 * kShare, kShare, 1.01 * kShare})
    {
        const Miss miss = missed(distance);
        Real side = relaxed;
        EXPECT_TRUE(loosen_upper(side, miss, tolerances)) << distance;
        EXPECT_DOUBLE_EQ(side, miss.value + kShare) << distance;
    }
}

TEST_F(RelaxationTest, Beyond)
{
    expect_held(relaxed, missed(1.001 * kAllowance));
    expect_held(relaxed, missed(kInfinity));
    expect_held(relaxed, missed(kNan));
}

TEST_F(RelaxationTest, Capped)
{
    Real side = relaxed;
    EXPECT_TRUE(loosen_upper(side, missed(kAllowance - 1.2 * kShare), tolerances));
    EXPECT_LT(side, kBound + kAllowance);
    EXPECT_TRUE(loosen_upper(side, missed(kAllowance - 0.5 * kShare), tolerances));
    EXPECT_TRUE(identical(side, kBound + kAllowance));
    expect_held(side, {.value = side, .bound = kBound, .own = kOwn});
}

TEST_F(RelaxationTest, Bounded)
{
    Real side = relaxed;
    Miss near{.value = side - 0.499 * kShare, .bound = kBound, .own = kOwn};
    int moves = 0;
    while (moves < 1000 && loosen_upper(side, near, tolerances))
    {
        ++moves;
        EXPECT_GT(side, near.value);
        near.value = side - 0.499 * kShare;
    }
    EXPECT_GT(moves, 190);
    EXPECT_LE(moves, 200);
    EXPECT_LE(side, kBound + kAllowance);
}

TEST_F(RelaxationTest, Exact)
{
    expect_held(kBound, {.value = kBound + 1e-9, .bound = kBound, .own = kStrict});
    expect_pinned(kBound, {.value = kBound, .bound = kBound, .own = kStrict});
    expect_pinned(kBound, {.value = kBound + 1e-9, .bound = kBound, .own = kStrict});
}

TEST_F(RelaxationTest, Fine)
{
    const Band fine{.absolute = 1e-14, .relative = 0.0};
    const Real above = std::nextafter(kBound, kInfinity);
    expect_held(kBound, {.value = kBound, .bound = kBound, .own = fine});
    expect_held(kBound, {.value = above, .bound = kBound, .own = fine});
}

TEST_F(RelaxationTest, Absent)
{
    expect_held(kInfinity, {.value = 1e300, .bound = kInfinity, .own = kOwn});
    expect_held(kLargest, {.value = kLargest, .bound = kLargest, .own = kOwn});
    Real lower = -kInfinity;
    EXPECT_FALSE(
        loosen_lower(lower, {.value = -1e300, .bound = -kInfinity, .own = kOwn}, tolerances));
    EXPECT_EQ(lower, -kInfinity);
}

TEST_F(RelaxationTest, Target)
{
    Real target = kBound;
    EXPECT_TRUE(loosen_target(target, missed(2e-4), tolerances));
    EXPECT_TRUE(identical(target, kBound + 2e-4));
    expect_pinned(target, missed(2e-4 + 0.5 * kShare));
    expect_pinned(target, missed(-2e-4));
    EXPECT_TRUE(loosen_target(target, missed(-3e-4), tolerances));
    EXPECT_TRUE(identical(target, kBound - 3e-4));
}

TEST_F(RelaxationTest, Rounded)
{
    const Real rounding = Tolerances::bound_move(kBound);
    expect_pinned(kBound, missed(0.5 * rounding));
    expect_pinned(kBound, missed(-0.5 * rounding));
    Real target = kBound;
    EXPECT_TRUE(loosen_target(target, missed(2.0 * rounding), tolerances));
    EXPECT_TRUE(identical(target, kBound + 2.0 * rounding));
    expect_pinned(target, missed(0.9 * kShare));
    EXPECT_TRUE(loosen_target(target, missed(-1.1 * kShare), tolerances));
}

TEST_F(RelaxationTest, Ended)
{
    Real target = kBound;
    Real distance = 2.0 * Tolerances::bound_move(kBound);
    int moves = 0;
    while (moves < 1000 && loosen_target(target, missed(distance), tolerances))
    {
        ++moves;
        distance += 1.001 * kShare;
    }
    EXPECT_GT(moves, 90);
    EXPECT_LE(moves, 101);
    EXPECT_LE(target, kBound + kAllowance);
}

TEST_F(RelaxationTest, Pinned)
{
    expect_pinned(kBound, missed(0.0));
    expect_pinned(kBound, missed(1.001 * kAllowance));
    expect_pinned(kBound, missed(kInfinity));
    expect_pinned(kBound, missed(kNan));
}

TEST_F(RelaxationTest, Tightened)
{
    constexpr Real kMultiplier = 1e8;
    constexpr Real kAbsorbed = 1e-4;
    Real side = kBound + kShare;
    const Real moved = tighten_upper(side, kBound, -kMultiplier, kAbsorbed);
    EXPECT_DOUBLE_EQ(side, kBound + 1e-12);
    EXPECT_TRUE(identical(moved, kBound + kShare - side));
    Real lower = -kBound - kShare;
    EXPECT_TRUE(identical(tighten_lower(lower, -kBound, kMultiplier, kAbsorbed), moved));
    EXPECT_TRUE(identical(lower, -side));
}

TEST_F(RelaxationTest, Affordable)
{
    for (const Real multiplier : {0.0, -1.0, 1e9, kNan})
    {
        Real side = kBound + kShare;
        EXPECT_EQ(tighten_upper(side, kBound, multiplier, kShare), 0.0) << multiplier;
        EXPECT_TRUE(identical(side, kBound + kShare)) << multiplier;
    }
    Real open = kInfinity;
    EXPECT_EQ(tighten_upper(open, kInfinity, -1e9, kShare), 0.0);
    EXPECT_EQ(open, kInfinity);
    Real exact = kBound;
    EXPECT_EQ(tighten_upper(exact, kBound, -1e9, kShare), 0.0);
}

TEST_F(RelaxationTest, TightenedTarget)
{
    for (const Real side : {1.0, -1.0})
    {
        for (const Real multiplier : {1e8, -1e8})
        {
            Real target = kBound + side * kShare;
            EXPECT_TRUE(tighten_target(target, kBound, multiplier, 1e-4));
            EXPECT_DOUBLE_EQ(target, kBound + side * 1e-12);
            EXPECT_FALSE(tighten_target(target, kBound, multiplier, 2e-4));
        }
    }
    Real target = kBound;
    EXPECT_FALSE(tighten_target(target, kBound, 1e9, 0.0));
    EXPECT_TRUE(identical(target, kBound));
}
