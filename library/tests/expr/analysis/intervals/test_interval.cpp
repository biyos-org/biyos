#include "bounds.hpp"
#include "core/numbers.hpp"
#include "expr/analysis/intervals/elementary.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"

#include <gtest/gtest.h>

#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace
{

using biyos::Bits;
using biyos::halfway;
using biyos::has_even;
using biyos::has_odd;
using biyos::hull;
using biyos::Interval;
using biyos::is_finite;
using biyos::is_zero_point;
using biyos::kLibmSteps;
using biyos::kLibmUlps;
using biyos::maximum;
using biyos::meet;
using biyos::minimum;
using biyos::Real;
using biyos::round_down;
using biyos::round_up;
using biyos::shifted;
using biyos::signs;
using biyos::wholes;
using biyos::widen_down;
using biyos::widen_up;
using biyos::test::exact;
using biyos::test::holds;
using biyos::test::within;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kLargest = (std::numeric_limits<Real>::max)();
constexpr Real kSmallest = std::numeric_limits<Real>::denorm_min();
constexpr Real kTiny = 1e-200;
constexpr int kBoundUlps = kLibmUlps + 1;
constexpr Interval kAll = Interval::entire();
constexpr Interval kRoot29705{0x1.58b3e8c4b60d7p+7, 0x1.58b3e8c4b60d8p+7};
constexpr Interval kRoot5501{0x1.28acc6a7fadcdp+6, 0x1.28acc6a7fadcep+6};

Bits bits(Real value)
{
    return std::bit_cast<Bits>(value);
}

Real ulp_of(Real value)
{
    if (std::fpclassify(value) == FP_ZERO || std::fpclassify(value) == FP_SUBNORMAL)
    {
        return kSmallest;
    }
    return std::ldexp(1.0, std::ilogb(value) - 52);
}

Real above(Real value, int ulps)
{
    return std::nextafter(value + ulps * ulp_of(value), kInfinity);
}

Real below(Real value, int ulps)
{
    return std::nextafter(value - ulps * ulp_of(value), -kInfinity);
}

std::vector<Real> exact_values()
{
    std::vector<Real> values{0.0, kSmallest, 3 * kSmallest, 0x1p-1022, 0.1, 1.0 / 3};
    for (const int exponent : {-1074, -1060, -1023, -1022, -60, -1, 0, 1, 52, 600, 1023})
    {
        const Real power = std::ldexp(1.0, exponent);
        values.push_back(power);
        values.push_back(std::nextafter(power, 0.0));
        values.push_back(std::nextafter(power, kInfinity));
    }
    const std::size_t n = values.size();
    for (std::size_t k = 0; k < n; ++k)
    {
        values.push_back(-values[k]);
    }
    return values;
}

}

TEST(IntervalTest, Bounds)
{
    EXPECT_TRUE(Interval(2.0, 1.0).is_empty());
    EXPECT_TRUE(Interval(kNan, 1.0).is_empty());
    EXPECT_TRUE(Interval(1.0, kNan).is_empty());
    EXPECT_TRUE(Interval(kInfinity, kInfinity).is_empty());
    EXPECT_TRUE(Interval(-kInfinity, -kInfinity).is_empty());
    EXPECT_FALSE(Interval(1.0, 1.0).is_empty());
    EXPECT_EQ(bits(Interval::empty().lower()), bits(kInfinity));
    EXPECT_EQ(bits(Interval::empty().upper()), bits(-kInfinity));
    EXPECT_EQ(bits(Interval(2.0, 1.0).lower()), bits(kInfinity));
    EXPECT_EQ(bits(Interval(2.0, 1.0).upper()), bits(-kInfinity));
    EXPECT_TRUE(exact(kAll, -kInfinity, kInfinity));
    EXPECT_TRUE(exact(Interval::point(-2.5), -2.5, -2.5));
    EXPECT_TRUE(Interval::point(kInfinity).is_empty());
    EXPECT_TRUE(Interval::point(kNan).is_empty());
    EXPECT_TRUE(exact(hull(Interval::empty(), {1.0, 2.0}), 1.0, 2.0));
    EXPECT_TRUE(exact(hull({-1.0, 0.0}, {1.0, 2.0}), -1.0, 2.0));
    EXPECT_TRUE(exact(meet({0.0, 2.0}, {1.0, 3.0}), 1.0, 2.0));
    EXPECT_TRUE(meet({0.0, 1.0}, {2.0, 3.0}).is_empty());
    EXPECT_TRUE(exact(signs({1.0, 2.0}, 1.0), 0.0, kInfinity));
    EXPECT_TRUE(exact(signs({-1.0, 1.0}, 1.0), -kInfinity, 0.0));
    EXPECT_TRUE(exact(signs({-1.0, 2.0}, 1.0), -kInfinity, kInfinity));
}

TEST(IntervalTest, Finite)
{
    EXPECT_TRUE(is_finite({0.0, 0.0}));
    EXPECT_TRUE(is_finite({-kLargest, kLargest}));
    EXPECT_FALSE(is_finite({-kInfinity, 0.0}));
    EXPECT_FALSE(is_finite({0.0, kInfinity}));
    EXPECT_FALSE(is_finite(kAll));
    EXPECT_FALSE(is_finite(Interval::empty()));
    EXPECT_FALSE(is_finite(Interval::point(kNan)));
}

TEST(IntervalTest, ZeroPoint)
{
    EXPECT_TRUE(is_zero_point({0.0, 0.0}));
    EXPECT_TRUE(is_zero_point({-0.0, 0.0}));
    EXPECT_TRUE(is_zero_point({0.0, -0.0}));
    EXPECT_FALSE(is_zero_point({0.0, kSmallest}));
    EXPECT_FALSE(is_zero_point({-kSmallest, 0.0}));
    EXPECT_FALSE(is_zero_point({-1.0, 1.0}));
    EXPECT_FALSE(is_zero_point(Interval::point(1.0)));
    EXPECT_FALSE(is_zero_point(kAll));
    EXPECT_FALSE(is_zero_point(Interval::empty()));
    EXPECT_FALSE(is_zero_point(Interval::point(kNan)));
}

TEST(IntervalTest, Steps)
{
    EXPECT_EQ(bits(shifted(1.0, 1)), bits(std::nextafter(1.0, kInfinity)));
    EXPECT_EQ(bits(shifted(1.0, -3)), bits(1.0 - 3 * 0x1p-53));
    EXPECT_EQ(bits(shifted(0.0, -1)), bits(-kSmallest));
    EXPECT_EQ(bits(shifted(-0.0, 1)), bits(kSmallest));
    EXPECT_EQ(bits(shifted(kSmallest, -2)), bits(-kSmallest));
    EXPECT_EQ(bits(shifted(kLargest, 1)), bits(kInfinity));
    EXPECT_EQ(bits(shifted(kInfinity, 5)), bits(kInfinity));
    EXPECT_EQ(bits(shifted(kInfinity, -1)), bits(kLargest));
    EXPECT_EQ(bits(shifted(-kInfinity, -5)), bits(-kInfinity));
    EXPECT_TRUE(std::isnan(shifted(kNan, 1)));
    EXPECT_EQ(bits(round_down(0.0)), bits(0.0));
    EXPECT_EQ(bits(round_down(-0.0)), bits(-kSmallest));
    EXPECT_EQ(bits(round_up(-0.0)), bits(-0.0));
    EXPECT_EQ(bits(round_up(0.0)), bits(kSmallest));
    EXPECT_EQ(bits(round_down(2.0)), bits(std::nextafter(2.0, 0.0)));
    EXPECT_EQ(bits(widen_down(1.0)), bits(shifted(1.0, -kLibmSteps)));
    EXPECT_EQ(bits(widen_up(1.0)), bits(shifted(1.0, kLibmSteps)));
}

TEST(IntervalTest, Halfway)
{
    EXPECT_EQ(bits(halfway(1.0, 2.0)), bits(1.5));
    EXPECT_EQ(bits(halfway(1.0, 4.0)), bits(2.0));
    EXPECT_EQ(bits(halfway(-1.0, 1.0)), bits(0.0));
    EXPECT_EQ(bits(halfway(-kInfinity, kInfinity)), bits(0.0));
    EXPECT_EQ(bits(halfway(1.0, shifted(1.0, 1))), bits(1.0));
    EXPECT_EQ(bits(halfway(kLargest, kInfinity)), bits(kLargest));
    EXPECT_EQ(bits(halfway(-4.0, -1.0)), bits(-2.0));
}

TEST(IntervalTest, Accuracy)
{
    for (const Real value : exact_values())
    {
        const Real high = above(value, kBoundUlps);
        const Real low = below(value, kBoundUlps);
        EXPECT_LE(widen_down(high), low) << value;
        EXPECT_GE(widen_up(low), high) << value;
    }
}

TEST(IntervalTest, Sums)
{
    const Interval sum = Interval(1.0, 2.0) + Interval(0.1, 0.2);
    EXPECT_TRUE(holds(sum, 1.1, 2.2));
    EXPECT_TRUE(within(sum, shifted(1.1, -1), shifted(2.2, 1)));
    EXPECT_TRUE(exact(Interval::point(0.0) + Interval(1.0, 2.0), 1.0, 2.0));
    EXPECT_TRUE(exact(Interval(-kInfinity, 0.0) + Interval(1.0, 2.0), -kInfinity, 2.0));
    EXPECT_TRUE(exact(Interval::point(kLargest) + Interval::point(kLargest), kLargest, kInfinity));
    EXPECT_TRUE((Interval::empty() + kAll).is_empty());
}

TEST(IntervalTest, Differences)
{
    const Interval difference = Interval(1.0, 2.0) - Interval(0.1, 0.2);
    EXPECT_TRUE(holds(difference, 1.0 - 0.2, 2.0 - 0.1));
    EXPECT_TRUE(within(difference, shifted(1.0 - 0.2, -1), shifted(2.0 - 0.1, 1)));
    EXPECT_TRUE(exact(Interval(1.0, 2.0) - Interval::point(0.0), 1.0, 2.0));
    EXPECT_TRUE(exact(Interval::point(0.0) - Interval(1.0, 2.0), -2.0, -1.0));
    EXPECT_TRUE(exact(kAll - kAll, -kInfinity, kInfinity));
    EXPECT_TRUE((kAll - Interval::empty()).is_empty());
}

TEST(IntervalTest, Hypotenuse)
{
    const Interval long_side = hypot(Interval(-4.0, 3.0), Interval(-3.0, 0.0));
    EXPECT_TRUE(holds(long_side, 0.0, 5.0));
    EXPECT_TRUE(within(long_side, 0.0, widen_up(5.0)));
    const Interval apart = hypot(Interval(-5.0, -3.0), Interval(4.0, 12.0));
    EXPECT_TRUE(holds(apart, 5.0, 13.0));
    EXPECT_TRUE(within(apart, widen_down(5.0), widen_up(13.0)));
    EXPECT_TRUE(holds(hypot(kAll, Interval::point(1.0)), 1.0, kInfinity));
    EXPECT_TRUE(within(hypot(Interval::point(3e200), Interval::point(4e200)), 4.9e200, 5.1e200));
    EXPECT_TRUE(hypot(Interval::empty(), kAll).is_empty());
    EXPECT_TRUE(hypot(kAll, Interval::empty()).is_empty());
}

TEST(IntervalTest, HypotenuseEnds)
{
    const Interval steep = hypot(Interval::point(131.0), Interval::point(112.0));
    EXPECT_TRUE(holds(steep, kRoot29705.lower(), kRoot29705.upper()));
    const Interval flat = hypot(Interval::point(74.0), Interval::point(5.0));
    EXPECT_TRUE(holds(flat, kRoot5501.lower(), kRoot5501.upper()));
}

TEST(IntervalTest, Products)
{
    EXPECT_TRUE(exact(Interval::point(0.0) * kAll, 0.0, 0.0));
    EXPECT_TRUE(holds(Interval::point(2.0) * Interval(-kInfinity, 1.0), -kInfinity, 2.0));
    EXPECT_TRUE(
        within(Interval::point(2.0) * Interval(-kInfinity, 1.0), -kInfinity, shifted(2.0, 1)));
    EXPECT_TRUE(holds(Interval(-2.0, 3.0) * Interval(-1.0, 4.0), -8.0, 12.0));
    EXPECT_TRUE(
        within(Interval(-2.0, 3.0) * Interval(-1.0, 4.0), shifted(-8.0, -1), shifted(12.0, 1)));
    const Interval negative(-kInfinity, -1.0);
    EXPECT_TRUE(holds(negative * negative, 1.0, kInfinity));
    EXPECT_TRUE(within(negative * negative, shifted(1.0, -1), kInfinity));
    EXPECT_TRUE(exact(Interval::point(kTiny) * Interval::point(kTiny), 0.0, kSmallest));
    EXPECT_TRUE(exact(Interval::point(-kTiny) * Interval::point(kTiny), -kSmallest, 0.0));
    EXPECT_TRUE((Interval::empty() * kAll).is_empty());
}

TEST(IntervalTest, Division)
{
    const Interval one = Interval::point(1.0);
    EXPECT_TRUE(holds(one / Interval(0.0, 1.0), 1.0, kInfinity));
    EXPECT_TRUE(within(one / Interval(0.0, 1.0), shifted(1.0, -1), kInfinity));
    EXPECT_TRUE(holds(one / Interval(-1.0, 0.0), -kInfinity, -1.0));
    EXPECT_TRUE(within(one / Interval(-1.0, 0.0), -kInfinity, shifted(-1.0, 1)));
    EXPECT_TRUE(exact(one / Interval(-1.0, 1.0), -kInfinity, kInfinity));
    EXPECT_TRUE(exact(Interval::point(0.0) / Interval(-1.0, 1.0), 0.0, 0.0));
    EXPECT_TRUE(exact(Interval(0.0, 2.0) / Interval(0.0, 1.0), 0.0, kInfinity));
    EXPECT_TRUE(exact(Interval(-1.0, 2.0) / Interval(0.0, 1.0), -kInfinity, kInfinity));
    EXPECT_TRUE(holds(Interval(-2.0, -1.0) / Interval(-1.0, 0.0), 1.0, kInfinity));
    EXPECT_TRUE(holds(Interval(1.0, 2.0) / Interval(2.0, 4.0), 0.25, 1.0));
    EXPECT_TRUE(
        within(Interval(1.0, 2.0) / Interval(2.0, 4.0), shifted(0.25, -1), shifted(1.0, 1)));
    EXPECT_TRUE(holds(Interval(1.0, 2.0) / Interval(-4.0, -2.0), -1.0, -0.25));
    EXPECT_TRUE(exact(kAll / Interval(1.0, kInfinity), -kInfinity, kInfinity));
    EXPECT_TRUE(holds(Interval(1.0, 2.0) / Interval(1.0, kInfinity), 0.0, 2.0));
    EXPECT_TRUE(within(Interval(1.0, 2.0) / Interval(1.0, kInfinity), 0.0, shifted(2.0, 1)));
    EXPECT_TRUE((Interval(1.0, 2.0) / Interval::point(0.0)).is_empty());
    EXPECT_TRUE((Interval::point(0.0) / Interval::point(0.0)).is_empty());
    EXPECT_TRUE((Interval(0.0, 1.0) / Interval::empty()).is_empty());
}

TEST(IntervalTest, Units)
{
    const Interval one = Interval::point(1.0);
    const Interval third(-1.0 / 3, 0.1);
    EXPECT_TRUE(exact(one * third, -1.0 / 3, 0.1));
    EXPECT_TRUE(exact(third * one, -1.0 / 3, 0.1));
    EXPECT_TRUE(exact(-one * third, -0.1, 1.0 / 3));
    EXPECT_TRUE(exact(third / one, -1.0 / 3, 0.1));
    EXPECT_TRUE(exact(third / -one, -0.1, 1.0 / 3));
    EXPECT_TRUE(exact(one * kAll, -kInfinity, kInfinity));
    EXPECT_TRUE(exact(Interval(-1.0, 1.0) * third, -1.0 / 3, 1.0 / 3));
    EXPECT_TRUE(within(one / Interval::point(3.0), shifted(1.0 / 3, -1), shifted(1.0 / 3, 1)));
    EXPECT_TRUE(holds(one / Interval::point(3.0), shifted(1.0 / 3, -1), shifted(1.0 / 3, 1)));
}

TEST(IntervalTest, Exact)
{
    EXPECT_TRUE(exact(abs(Interval(-3.0, 2.0)), 0.0, 3.0));
    EXPECT_TRUE(exact(abs(Interval(-3.0, -2.0)), 2.0, 3.0));
    EXPECT_TRUE(exact(abs(Interval(2.0, 3.0)), 2.0, 3.0));
    EXPECT_TRUE(exact(-Interval(1.0, 2.0), -2.0, -1.0));
    EXPECT_TRUE(exact(maximum({-1.0, 2.0}, {0.0, 1.0}), 0.0, 2.0));
    EXPECT_TRUE(exact(minimum({-1.0, 2.0}, {0.0, 1.0}), -1.0, 1.0));
    EXPECT_TRUE(maximum(Interval::empty(), {0.0, 1.0}).is_empty());
    EXPECT_TRUE(minimum({0.0, 1.0}, Interval::empty()).is_empty());
    EXPECT_TRUE(abs(Interval::empty()).is_empty());
}

TEST(IntervalTest, Wholes)
{
    EXPECT_TRUE(exact(wholes({-1.5, 2.5}), -1.0, 2.0));
    EXPECT_TRUE(exact(wholes({-2.0, 3.0}), -2.0, 3.0));
    EXPECT_TRUE(exact(wholes({0.5, kInfinity}), 1.0, kInfinity));
    EXPECT_TRUE(wholes({0.25, 0.75}).is_empty());
    EXPECT_TRUE(wholes(Interval::empty()).is_empty());
}

TEST(IntervalTest, Parity)
{
    EXPECT_TRUE(has_even(Interval::point(-2.0)));
    EXPECT_FALSE(has_odd(Interval::point(-2.0)));
    EXPECT_FALSE(has_even(Interval::point(-3.0)));
    EXPECT_TRUE(has_odd(Interval::point(-3.0)));
    EXPECT_TRUE(has_even({1.0, 2.0}));
    EXPECT_TRUE(has_odd({1.0, 2.0}));
}
