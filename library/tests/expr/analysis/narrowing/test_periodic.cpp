#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/node.hpp"
#include "narrowed.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <numbers>

namespace
{

using biyos::Interval;
using biyos::kInfinity;
using biyos::kLargest;
using biyos::Operator;
using biyos::Real;
using biyos::test::Bracket;
using biyos::test::exact;
using biyos::test::expect_held;
using biyos::test::fits;
using biyos::test::narrowed_child;

constexpr Real kPi = std::numbers::pi;
constexpr int kTurns = 200;

constexpr std::array kWaves{
    Bracket{.op = Operator::Sin, .x = 0.9, .lower = 0.7833269096274833},
    Bracket{.op = Operator::Sin, .x = -2.0, .lower = -0.9092974268256817},
    Bracket{.op = Operator::Sin, .x = 2.2, .lower = 0.80849640381959},
    Bracket{.op = Operator::Sin, .x = 1000.5, .lower = 0.9952739571052135},
    Bracket{.op = Operator::Sin, .x = -1000.5, .lower = -0.9952739571052136},
    Bracket{.op = Operator::Sin, .x = 1.00000025e6, .lower = -0.10735686657997945},
    Bracket{.op = Operator::Cos, .x = 0.9, .lower = 0.6216099682706644},
    Bracket{.op = Operator::Cos, .x = -2.0, .lower = -0.4161468365471424},
    Bracket{.op = Operator::Cos, .x = 3.3, .lower = -0.987479769908865},
    Bracket{.op = Operator::Cos, .x = 1000.5, .lower = 0.09710690144438526},
    Bracket{.op = Operator::Cos, .x = -1000.5, .lower = 0.09710690144438526},
    Bracket{.op = Operator::Cos, .x = 1.00000025e6, .lower = 0.9942205505812723},
    Bracket{.op = Operator::Tan, .x = 0.9, .lower = 1.2601582175503392},
    Bracket{.op = Operator::Tan, .x = -2.0, .lower = 2.185039863261519},
    Bracket{.op = Operator::Tan, .x = 1.57, .lower = 1255.7655915007895},
    Bracket{.op = Operator::Tan, .x = 1000.5, .lower = 10.249260786837313},
    Bracket{.op = Operator::Tan, .x = -1000.5, .lower = -10.249260786837315},
    Bracket{.op = Operator::Tan, .x = 1.00000025e6, .lower = -0.10798093694322966},
};

}

TEST(NarrowingTest, Waves)
{
    expect_held(kWaves);
}

TEST(NarrowingTest, Sine)
{
    const Interval node(0.5, 2.0);
    EXPECT_TRUE(fits(narrowed_child(Operator::Sin, node, {0.0, 3.0}), kPi / 6, 5 * kPi / 6));
    EXPECT_TRUE(fits(narrowed_child(Operator::Sin, node, {3.0, 9.0}), 13 * kPi / 6, 17 * kPi / 6));
    EXPECT_TRUE(
        fits(narrowed_child(Operator::Sin, node, {-6.0, 0.0}), -11 * kPi / 6, -7 * kPi / 6));
    EXPECT_TRUE(fits(narrowed_child(Operator::Sin, node, {1.0, 9.0}), 1.0, 17 * kPi / 6));
    EXPECT_TRUE(narrowed_child(Operator::Sin, node, {3.0, 6.0}).is_empty());
    EXPECT_TRUE(narrowed_child(Operator::Sin, {2.0, 3.0}, {0.0, 9.0}).is_empty());
}

TEST(NarrowingTest, Cosine)
{
    const Interval node(-1.0, -0.5);
    EXPECT_TRUE(fits(narrowed_child(Operator::Cos, node, {0.0, 6.0}), 2 * kPi / 3, 4 * kPi / 3));
    EXPECT_TRUE(fits(narrowed_child(Operator::Cos, node, {-6.0, 0.0}), -4 * kPi / 3, -2 * kPi / 3));
    EXPECT_TRUE(fits(narrowed_child(Operator::Cos, node, {3.0, 9.0}), 3.0, 9.0));
    EXPECT_TRUE(narrowed_child(Operator::Cos, node, {-1.0, 1.0}).is_empty());
}

TEST(NarrowingTest, WaveZeros)
{
    const Interval zero(0.0, 0.0);
    EXPECT_TRUE(exact(narrowed_child(Operator::Sin, zero, {-2.0, 0.0}), 0.0, 0.0));
    EXPECT_TRUE(exact(narrowed_child(Operator::Tan, zero, {-1.0, 1.0}), 0.0, 0.0));
    EXPECT_TRUE(exact(narrowed_child(Operator::Cos, {1.0, 1.0}, {0.0, 1.0}), 0.0, 0.0));
}

TEST(NarrowingTest, WaveEnds)
{
    for (int turn = -kTurns; turn <= kTurns; ++turn)
    {
        const Real start = 2.0 * kPi * turn;
        const Interval child(start - 1.0, start + 4.0);
        const Interval found = narrowed_child(Operator::Sin, {0.0, 1.0}, child);
        EXPECT_LE(std::sin(found.lower()), 0.0) << turn;
        EXPECT_LE(std::sin(found.upper()), 0.0) << turn;
        EXPECT_TRUE(fits(found, start, start + kPi)) << turn;
    }
}

TEST(NarrowingTest, TangentPoles)
{
    const Interval above(1.0, kInfinity);
    EXPECT_TRUE(fits(narrowed_child(Operator::Tan, above, {0.0, 3.0}), kPi / 4, kPi / 2));
    EXPECT_TRUE(fits(narrowed_child(Operator::Tan, above, {2.0, 6.0}), 5 * kPi / 4, 3 * kPi / 2));
    EXPECT_TRUE(fits(narrowed_child(Operator::Tan, above, {0.0, 6.0}), kPi / 4, 3 * kPi / 2));
    EXPECT_TRUE(narrowed_child(Operator::Tan, {-1.0, 1.0}, {1.0, 2.0}).is_empty());
}

TEST(NarrowingTest, UnboundedAngle)
{
    const Interval node(0.5, 1.0);
    const Interval right = narrowed_child(Operator::Sin, node, {3.0, kInfinity});
    EXPECT_TRUE(fits(right, 13 * kPi / 6, kInfinity));
    const Interval left = narrowed_child(Operator::Sin, node, {-kInfinity, 0.0});
    EXPECT_TRUE(fits(left, -kInfinity, -7 * kPi / 6));
    EXPECT_TRUE(narrowed_child(Operator::Cos, {2.0, 3.0}, Interval::entire()).is_empty());
}

TEST(NarrowingTest, HugeAngle)
{
    const Interval child(-kLargest, kLargest);
    for (const Operator op : {Operator::Sin, Operator::Cos, Operator::Tan})
    {
        EXPECT_TRUE(exact(narrowed_child(op, {0.25, 0.5}, child), -kLargest, kLargest));
    }
}
