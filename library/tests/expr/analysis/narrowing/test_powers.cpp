#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/node.hpp"
#include "narrowed.hpp"

#include <gtest/gtest.h>

#include <array>
#include <vector>

namespace
{

using biyos::Interval;
using biyos::kInfinity;
using biyos::Operator;
using biyos::Real;
using biyos::test::Bracket;
using biyos::test::exact;
using biyos::test::expect_held;
using biyos::test::fits;
using biyos::test::narrowed_child;
using biyos::test::narrowed_children;

constexpr Interval kReals = Interval::entire();
constexpr Interval kWide{-9.0, 9.0};

constexpr Operator kPlain = Operator::ConstantPower;
constexpr Operator kSigned = Operator::SignPower;

constexpr std::array kPowers{
    Bracket{.op = kPlain, .x = 1.1, .lower = 1.3310000000000002, .exponent = 3.0},
    Bracket{.op = kPlain, .x = -1.1, .lower = -1.3310000000000004, .exponent = 3.0},
    Bracket{.op = kPlain, .x = -1.3, .lower = 1.69, .exponent = 2.0},
    Bracket{.op = kPlain, .x = 1.3, .lower = 0.45516613563950836, .exponent = -3.0},
    Bracket{.op = kPlain, .x = -1.3, .lower = 0.5917159763313609, .exponent = -2.0},
    Bracket{.op = kPlain, .x = 2.7, .lower = 4.436552715791845, .exponent = 1.5},
    Bracket{.op = kPlain, .x = 0.2, .lower = 2.2360679774997894, .exponent = -0.5},
    Bracket{.op = kPlain, .x = 9.1, .lower = 1.2471082126890045, .exponent = 0.1},
    Bracket{.op = kSigned, .x = 1.1, .lower = 1.2100000000000002, .exponent = 2.0},
    Bracket{.op = kSigned, .x = -1.1, .lower = -1.2100000000000004, .exponent = 2.0},
    Bracket{.op = kSigned, .x = -2.7, .lower = -4.436552715791846, .exponent = 1.5},
    Bracket{.op = kSigned, .x = 0.2, .lower = 0.4472135954999579, .exponent = 0.5},
};

Interval narrowed_base(Interval node, Real exponent, Interval base)
{
    return narrowed_child(Operator::ConstantPower, node, base, exponent);
}

std::vector<Interval> narrowed_power(Interval node, Interval base, Interval exponent)
{
    return narrowed_children(Operator::Power, node, {base, exponent});
}

}

TEST(NarrowingTest, PowerBrackets)
{
    expect_held(kPowers);
}

TEST(NarrowingTest, EvenPower)
{
    EXPECT_TRUE(fits(narrowed_base({4.0, 9.0}, 2.0, kWide), -3.0, 3.0));
    EXPECT_TRUE(fits(narrowed_base({4.0, 9.0}, 2.0, {-1.0, 9.0}), 2.0, 3.0));
    EXPECT_TRUE(fits(narrowed_base({4.0, 9.0}, 2.0, {-9.0, 1.0}), -3.0, -2.0));
    EXPECT_TRUE(narrowed_base({-9.0, -4.0}, 2.0, kReals).is_empty());
}

TEST(NarrowingTest, OddPower)
{
    EXPECT_TRUE(fits(narrowed_base({-8.0, 27.0}, 3.0, kWide), -2.0, 3.0));
    EXPECT_TRUE(fits(narrowed_base({8.0, 27.0}, 3.0, kWide), 2.0, 3.0));
    EXPECT_TRUE(fits(narrowed_base({-27.0, -8.0}, 3.0, kWide), -3.0, -2.0));
}

TEST(NarrowingTest, NegativePower)
{
    EXPECT_TRUE(fits(narrowed_base({0.5, kInfinity}, -1.0, kWide), 0.0, 2.0));
    EXPECT_TRUE(fits(narrowed_base({-0.5, 0.5}, -1.0, {-1.0, 9.0}), 2.0, 9.0));
    EXPECT_TRUE(fits(narrowed_base({0.25, 4.0}, -2.0, {-0.25, 9.0}), 0.5, 2.0));
}

TEST(NarrowingTest, FractionalPower)
{
    EXPECT_TRUE(fits(narrowed_base({-2.0, 3.0}, 0.5, {-5.0, 99.0}), 0.0, 9.0));
    EXPECT_TRUE(fits(narrowed_base({2.0, 3.0}, 0.5, {-5.0, 99.0}), 4.0, 9.0));
    EXPECT_TRUE(narrowed_base(kReals, 0.5, {-5.0, -1.0}).is_empty());
}

TEST(NarrowingTest, ZeroPower)
{
    EXPECT_TRUE(exact(narrowed_base({1.0, 1.0}, 0.0, kWide), -9.0, 9.0));
    EXPECT_TRUE(narrowed_base({2.0, 3.0}, 0.0, kWide).is_empty());
}

TEST(NarrowingTest, SignPower)
{
    EXPECT_TRUE(fits(narrowed_child(Operator::SignPower, {-4.0, 9.0}, kWide, 2.0), -2.0, 3.0));
    EXPECT_TRUE(fits(narrowed_child(Operator::SignPower, {4.0, 9.0}, kWide, 2.0), 2.0, 3.0));
    EXPECT_TRUE(fits(narrowed_child(Operator::SignPower, {-9.0, -4.0}, kWide, 2.0), -3.0, -2.0));
}

TEST(NarrowingTest, Exponent)
{
    const std::vector<Interval> found = narrowed_power({4.0, 8.0}, {2.0, 2.0}, kWide);
    EXPECT_TRUE(exact(found[0], 2.0, 2.0));
    EXPECT_TRUE(fits(found[1], 2.0, 3.0));
    const std::vector<Interval> falling = narrowed_power({4.0, 8.0}, {0.5, 0.5}, kWide);
    EXPECT_TRUE(fits(falling[1], -3.0, -2.0));
    EXPECT_TRUE(narrowed_power({-8.0, -4.0}, {0.0, 9.0}, kWide)[1].is_empty());
}

TEST(NarrowingTest, Base)
{
    const Interval eight(8.0, 8.0);
    EXPECT_TRUE(fits(narrowed_power(eight, kWide, {3.0, 3.0})[0], 2.0, 2.0));
    EXPECT_TRUE(fits(narrowed_power(-eight, kWide, {2.5, 3.5})[0], -2.0, -2.0));
    EXPECT_TRUE(fits(narrowed_power({4.0, 4.0}, {-9.0, -1.0}, {1.5, 2.5})[0], -2.0, -2.0));
    EXPECT_TRUE(narrowed_power(eight, {-9.0, -1.0}, {2.25, 2.75})[0].is_empty());
}

TEST(NarrowingTest, MissedPower)
{
    const Interval three(-3.0, -3.0);
    const std::vector<Interval> found = narrowed_power({-152.0, -152.0}, three, {2.0, 5.0});
    EXPECT_TRUE(found[0].is_empty());
    EXPECT_TRUE(found[1].is_empty());
}
