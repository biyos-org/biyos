#include "cones/wide.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "noise.hpp"
#include "points.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>
#include <numbers>

namespace
{

using biyos::kInfinity;
using biyos::kLargest;
using biyos::kTiniest;
using biyos::Real;
using biyos::cones::exp_of;
using biyos::cones::log_of;
using biyos::cones::norm_of;
using biyos::cones::Wide;
using biyos::test::agrees;
using biyos::test::rounding;

using std::numbers::ln2;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr std::array kSizes{0.0, -0.0, 1.0, -3.0, 0.1, kTiniest, -kTiniest, kLargest, -kLargest};
constexpr std::array kPowers{0.0, 1e-9, -0.3, 1.0, 30.0, -300.0, 700.0};

struct Pinned
{
    Real power;
    Real part;
    int exponent;
};

constexpr std::array kPinned{
    Pinned{.power = 5000.0, .part = 0.6950575997971875, .exponent = 7214},
    Pinned{.power = -5000.0, .part = 0.7193648413396186, .exponent = -7213},
};

bool matches(Real value, Real expected)
{
    return biyos::test::tolerances().compares_equal(value / expected, 1.0);
}

}

TEST(WideTest, Value)
{
    for (const Real size : kSizes)
    {
        EXPECT_EQ(Wide(size).value(), size);
        EXPECT_EQ((-Wide(size)).value(), -size);
        EXPECT_EQ((Wide(size) + 0.0).value(), size);
        EXPECT_EQ((Wide(size) - size).value(), 0.0);
        EXPECT_EQ((Wide(size) * 1.0).value(), size);
    }
    EXPECT_EQ(Wide().value(), 0.0);
    EXPECT_EQ(Wide(3.0, 4).value(), 48.0);
    EXPECT_EQ(Wide(48.0).at(4), 3.0);
    EXPECT_EQ(Wide(1.0).at(1024), 0x1p-1024);
    EXPECT_EQ(Wide(1.0).at(-1023), 0x1p1023);
}

TEST(WideTest, Beyond)
{
    const Wide large = Wide(kLargest) * kLargest;
    const Wide small = Wide(kTiniest) * kTiniest;
    EXPECT_EQ(large.value(), kInfinity);
    EXPECT_EQ(small.value(), 0.0);
    EXPECT_EQ((large / kLargest).value(), kLargest);
    EXPECT_EQ((small / kTiniest).value(), kTiniest);
    EXPECT_EQ((large - Wide(kLargest) * (kLargest / 2.0)).exponent(), large.exponent() - 1);
    EXPECT_EQ((large + small - large).value(), 0.0);
    EXPECT_EQ((Wide(0.75) * kTiniest / 0.75).value(), kTiniest);
}

TEST(WideTest, Order)
{
    const Wide large = Wide(kLargest) * kLargest;
    const Wide small = Wide(kTiniest) * kTiniest;
    EXPECT_LT(Wide(kLargest), large);
    EXPECT_LT(large, Wide(kInfinity));
    EXPECT_LT(-large, Wide(-kLargest));
    EXPECT_GT(small, Wide(0.0));
    EXPECT_LT(small, Wide(kTiniest));
    EXPECT_EQ(lesser(large, Wide(1.0)).value(), 1.0);
    EXPECT_EQ(larger(small, Wide(0.0)).exponent(), small.exponent());
    EXPECT_FALSE(small < small);
    EXPECT_LT(Wide(0.0), Wide(1.0, -5000));
    EXPECT_LT(Wide(1.0, 5000), Wide(kInfinity));
}

TEST(WideTest, Special)
{
    EXPECT_EQ((Wide(1.0) / 0.0).value(), kInfinity);
    EXPECT_EQ((Wide(-1.0) / 0.0).value(), -kInfinity);
    EXPECT_EQ((Wide(1.0) / kInfinity).value(), 0.0);
    EXPECT_EQ((Wide(kInfinity) + 1.0).value(), kInfinity);
    EXPECT_EQ((Wide(kInfinity) * -kTiniest).value(), -kInfinity);
    EXPECT_TRUE(std::isnan((Wide(kInfinity) * 0.0).value()));
    EXPECT_TRUE(std::isnan((Wide(kInfinity) - kInfinity).value()));
    EXPECT_TRUE(std::isnan((Wide(0.0) / 0.0).value()));
    EXPECT_TRUE(std::isnan((Wide(kNan) + 1.0).value()));
    EXPECT_TRUE(std::isnan(lesser(Wide(1.0), Wide(kNan)).value()));
    EXPECT_TRUE(std::isnan(larger(Wide(kNan), Wide(1.0)).value()));
    EXPECT_FALSE(Wide(kNan) < Wide(1.0));
    EXPECT_FALSE(Wide(kNan) > Wide(1.0));
}

TEST(WideTest, Norm)
{
    const Wide large = Wide(kLargest) * kLargest;
    const Wide small = Wide(kTiniest) * kTiniest;
    EXPECT_EQ(norm_of(3.0, -4.0).value(), 5.0);
    EXPECT_EQ(norm_of(0.0, 0.0).value(), 0.0);
    EXPECT_TRUE(matches((norm_of(large * 3.0, large * 4.0) / large).value(), 5.0));
    EXPECT_TRUE(matches((norm_of(small * 3.0, small * 4.0) / small).value(), 5.0));
    EXPECT_EQ((norm_of(small, large) / large).value(), 1.0);
    EXPECT_EQ(norm_of(-kInfinity, 1.0).value(), kInfinity);
    EXPECT_TRUE(std::isnan(norm_of(kNan, 1.0).value()));
}

TEST(WideTest, Logarithm)
{
    EXPECT_EQ(log_of(3.0), std::log(3.0));
    EXPECT_TRUE(matches(log_of(kTiniest), -1074.0 * ln2));
    EXPECT_TRUE(matches(log_of(Wide(kTiniest) * kTiniest), -2148.0 * ln2));
    EXPECT_TRUE(matches(log_of(Wide(1.0, 5000)), 5000.0 * ln2));
    EXPECT_EQ(log_of(0.0), -kInfinity);
    EXPECT_EQ(log_of(kInfinity), kInfinity);
    EXPECT_TRUE(std::isnan(log_of(-1.0)));
    EXPECT_TRUE(std::isnan(log_of(kNan)));
}

TEST(WideTest, Exponential)
{
    for (const Real power : kPowers)
    {
        EXPECT_TRUE(matches(exp_of(power).value(), std::exp(power))) << power;
    }
    for (const Real power : {-1e6, -5000.0, 5000.0, 1e6})
    {
        EXPECT_TRUE(matches(log_of(exp_of(power)), power)) << power;
    }
    for (const Pinned &pinned : kPinned)
    {
        const Real part = exp_of(pinned.power).at(pinned.exponent);
        EXPECT_TRUE(agrees(part, pinned.part, rounding(1, pinned.part))) << part;
    }
    EXPECT_EQ(exp_of(-kLargest).value(), 0.0);
    EXPECT_EQ(exp_of(-kInfinity).value(), 0.0);
    EXPECT_EQ(exp_of(kLargest).value(), kInfinity);
    EXPECT_EQ(exp_of(kInfinity).value(), kInfinity);
    EXPECT_TRUE(std::isnan(exp_of(kNan).value()));
}
