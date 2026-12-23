#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "expr/graph/node.hpp"
#include "narrowed.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <vector>

namespace
{

using biyos::Interval;
using biyos::kHalfPiDown;
using biyos::kHalfPiUp;
using biyos::kInfinity;
using biyos::Operator;
using biyos::Real;
using biyos::test::Bracket;
using biyos::test::exact;
using biyos::test::expect_held;
using biyos::test::fits;
using biyos::test::holds;
using biyos::test::name_of;
using biyos::test::narrowed_child;
using biyos::test::narrowed_children;
using biyos::test::within;

constexpr Interval kReals = Interval::entire();
constexpr Real kHalf = 0.5;
constexpr Real kShare = 1e-6;

struct Pair
{
    Operator op;
    Real x;
    Real value;
};

constexpr std::array kPairs{
    Pair{.op = Operator::Exp, .x = 0.0, .value = 1.0},
    Pair{.op = Operator::Log, .x = 1.0, .value = 0.0},
    Pair{.op = Operator::Sqrt, .x = 9.0, .value = 3.0},
    Pair{.op = Operator::Abs, .x = -3.0, .value = 3.0},
    Pair{.op = Operator::Asin, .x = 0.0, .value = 0.0},
    Pair{.op = Operator::Acos, .x = 1.0, .value = 0.0},
    Pair{.op = Operator::Atan, .x = 0.0, .value = 0.0},
    Pair{.op = Operator::Sinh, .x = 0.0, .value = 0.0},
    Pair{.op = Operator::Cosh, .x = 0.0, .value = 1.0},
    Pair{.op = Operator::Tanh, .x = 0.0, .value = 0.0},
    Pair{.op = Operator::Asinh, .x = 0.0, .value = 0.0},
    Pair{.op = Operator::Acosh, .x = 1.0, .value = 0.0},
    Pair{.op = Operator::Atanh, .x = 0.0, .value = 0.0},
    Pair{.op = Operator::Erf, .x = 0.0, .value = 0.0},
    Pair{.op = Operator::Entropy, .x = 1.0, .value = 0.0},
    Pair{.op = Operator::Entropy, .x = 0.0, .value = 0.0},
};

constexpr std::array kBrackets{
    Bracket{.op = Operator::Exp, .x = 0.7, .lower = 2.013752707470476},
    Bracket{.op = Operator::Exp, .x = -3.3, .lower = 0.03688316740124001},
    Bracket{.op = Operator::Exp, .x = 300.1, .lower = 2.1467131625231983e130},
    Bracket{.op = Operator::Log, .x = 0.3, .lower = -1.2039728043259361},
    Bracket{.op = Operator::Log, .x = 1.1, .lower = 0.09531017980432493},
    Bracket{.op = Operator::Log, .x = 7.0e8, .lower = 20.366590893007675},
    Bracket{.op = Operator::Sqrt, .x = 0.7, .lower = 0.8366600265340755},
    Bracket{.op = Operator::Sqrt, .x = 2.3, .lower = 1.51657508881031},
    Bracket{.op = Operator::Sqrt, .x = 1.0e-9, .lower = 3.162277660168379e-5},
    Bracket{.op = Operator::Asin, .x = 0.3, .lower = 0.30469265401539747},
    Bracket{.op = Operator::Asin, .x = -0.99, .lower = -1.4292568534704695},
    Bracket{.op = Operator::Asin, .x = 0.9999, .lower = 1.5566540733173844},
    Bracket{.op = Operator::Acos, .x = 0.3, .lower = 1.266103672779499},
    Bracket{.op = Operator::Acos, .x = -0.99, .lower = 3.0000531802653656},
    Bracket{.op = Operator::Acos, .x = 0.9999, .lower = 0.014142253477512098},
    Bracket{.op = Operator::Atan, .x = 0.3, .lower = 0.29145679447786704},
    Bracket{.op = Operator::Atan, .x = -11.0, .lower = -1.4801364395941516},
    Bracket{.op = Operator::Atan, .x = 1.0e8, .lower = 1.5707963167948966},
    Bracket{.op = Operator::Sinh, .x = 0.3, .lower = 0.3045202934471426},
    Bracket{.op = Operator::Sinh, .x = -4.4, .lower = -40.719295662532545},
    Bracket{.op = Operator::Cosh, .x = 0.3, .lower = 1.0453385141288605},
    Bracket{.op = Operator::Cosh, .x = -4.4, .lower = 40.7315730024356},
    Bracket{.op = Operator::Tanh, .x = 0.3, .lower = 0.29131261245159085},
    Bracket{.op = Operator::Tanh, .x = -4.4, .lower = -0.9996985792838805},
    Bracket{.op = Operator::Asinh, .x = 0.3, .lower = 0.2956730475634224},
    Bracket{.op = Operator::Asinh, .x = -44.0, .lower = -4.477465921704088},
    Bracket{.op = Operator::Acosh, .x = 1.0001, .lower = 0.014142017775251545},
    Bracket{.op = Operator::Acosh, .x = 44.0, .lower = 4.477207657226921},
    Bracket{.op = Operator::Atanh, .x = 0.3, .lower = 0.3095196042031117},
    Bracket{.op = Operator::Atanh, .x = -0.999, .lower = -3.8002011672502},
    Bracket{.op = Operator::Entropy, .x = 0.1, .lower = -0.23025850929940458},
    Bracket{.op = Operator::Entropy, .x = 0.36, .lower = -0.3677944491115133},
    Bracket{.op = Operator::Entropy, .x = 0.4, .lower = -0.3665162927496621},
    Bracket{.op = Operator::Entropy, .x = 7.7, .lower = 15.717396532219214},
    Bracket{.op = Operator::Erf, .x = 0.3, .lower = 0.3286267594591274},
    Bracket{.op = Operator::Erf, .x = -2.2, .lower = -0.9981371537020182},
};

std::vector<Interval> narrowed_angle(Interval node, Interval y, Interval x)
{
    return narrowed_children(Operator::Atan2, node, {y, x});
}

}

TEST(NarrowingTest, ExactValues)
{
    for (const Pair &pair : kPairs)
    {
        const Interval child(pair.x - kHalf, pair.x + kHalf);
        const Interval found = narrowed_child(pair.op, Interval::point(pair.value), child);
        EXPECT_TRUE(holds(found, pair.x, pair.x)) << name_of(pair.op);
        EXPECT_TRUE(within(found, pair.x - kShare, pair.x + kShare)) << name_of(pair.op);
    }
}

TEST(NarrowingTest, Brackets)
{
    expect_held(kBrackets);
}

TEST(NarrowingTest, Exponential)
{
    EXPECT_TRUE(fits(narrowed_child(Operator::Exp, {-2.0, 1.0}, {-9.0, 9.0}), -9.0, 0.0));
    EXPECT_TRUE(fits(narrowed_child(Operator::Exp, {1.0, kInfinity}, {-9.0, 9.0}), 0.0, 9.0));
    EXPECT_TRUE(narrowed_child(Operator::Exp, {-2.0, -1.0}, kReals).is_empty());
}

TEST(NarrowingTest, LogarithmPole)
{
    EXPECT_TRUE(fits(narrowed_child(Operator::Log, {-kInfinity, 0.0}, {-1.0, 5.0}), 0.0, 1.0));
    EXPECT_TRUE(narrowed_child(Operator::Log, kReals, {-5.0, 0.0}).is_empty());
}

TEST(NarrowingTest, Root)
{
    EXPECT_TRUE(fits(narrowed_child(Operator::Sqrt, {-1.0, 2.0}, {-3.0, 9.0}), 0.0, 4.0));
    EXPECT_TRUE(fits(narrowed_child(Operator::Sqrt, {2.0, 9.0}, {-3.0, 9.0}), 4.0, 9.0));
    EXPECT_TRUE(narrowed_child(Operator::Sqrt, {-2.0, -1.0}, kReals).is_empty());
}

TEST(NarrowingTest, Magnitude)
{
    const Interval node(1.0, 2.0);
    EXPECT_TRUE(exact(narrowed_child(Operator::Abs, node, {-3.0, 3.0}), -2.0, 2.0));
    EXPECT_TRUE(exact(narrowed_child(Operator::Abs, node, {-3.0, 0.5}), -2.0, -1.0));
    EXPECT_TRUE(exact(narrowed_child(Operator::Abs, node, {-0.5, 3.0}), 1.0, 2.0));
    EXPECT_TRUE(narrowed_child(Operator::Abs, node, {-0.5, 0.5}).is_empty());
}

TEST(NarrowingTest, Catenary)
{
    const Interval node(1.0, std::cosh(2.0));
    EXPECT_TRUE(fits(narrowed_child(Operator::Cosh, node, {-9.0, 1.0}), -2.0, 1.0));
    EXPECT_TRUE(fits(narrowed_child(Operator::Cosh, node, {-1.0, 9.0}), -1.0, 2.0));
    EXPECT_TRUE(narrowed_child(Operator::Cosh, {-9.0, 0.5}, kReals).is_empty());
}

TEST(NarrowingTest, AcoshDomain)
{
    EXPECT_TRUE(fits(narrowed_child(Operator::Acosh, {-1.0, 9.0}, {-5.0, 2.0}), 1.0, 2.0));
    EXPECT_TRUE(narrowed_child(Operator::Acosh, kReals, {0.0, 0.5}).is_empty());
}

TEST(NarrowingTest, ArcDomain)
{
    EXPECT_TRUE(exact(narrowed_child(Operator::Asin, kReals, {-3.0, 3.0}), -1.0, 1.0));
    EXPECT_TRUE(exact(narrowed_child(Operator::Acos, kReals, {-3.0, 3.0}), -1.0, 1.0));
    EXPECT_TRUE(exact(narrowed_child(Operator::Atanh, kReals, {-3.0, 3.0}), -1.0, 1.0));
    EXPECT_TRUE(narrowed_child(Operator::Asin, {2.0, 3.0}, kReals).is_empty());
}

TEST(NarrowingTest, AtanPole)
{
    EXPECT_TRUE(fits(narrowed_child(Operator::Atan, {0.0, 2.0}, kReals), 0.0, kInfinity));
    EXPECT_TRUE(fits(narrowed_child(Operator::Atan, {-2.0, 0.0}, kReals), -kInfinity, 0.0));
    EXPECT_TRUE(fits(narrowed_child(Operator::Atan, {0.0, kHalfPiUp}, kReals), 0.0, kInfinity));
    EXPECT_TRUE(narrowed_child(Operator::Atan, {2.0, 3.0}, kReals).is_empty());
    EXPECT_TRUE(narrowed_child(Operator::Atan, {kHalfPiUp, 2.0}, kReals).is_empty());
    EXPECT_TRUE(narrowed_child(Operator::Atan, {-2.0, -kHalfPiUp}, kReals).is_empty());
}

TEST(NarrowingTest, AtanSteep)
{
    const Interval found = narrowed_child(Operator::Atan, {-kHalfPiDown, kHalfPiDown}, kReals);
    EXPECT_TRUE(holds(found, -1.6e16, 1.6e16));
    EXPECT_TRUE(within(found, -1.7e16, 1.7e16));
}

TEST(NarrowingTest, EntropyParts)
{
    const Interval node(-0.25, 0.0);
    EXPECT_TRUE(fits(narrowed_child(Operator::Entropy, node, {-1.0, 5.0}), 0.0, 1.0));
    const Interval right = narrowed_child(Operator::Entropy, node, {0.25, 5.0});
    EXPECT_TRUE(holds(right, 0.7, 1.0));
    EXPECT_TRUE(within(right, 0.6, 1.0 + kShare));
    EXPECT_TRUE(narrowed_child(Operator::Entropy, {-2.0, -1.0}, kReals).is_empty());
}

TEST(NarrowingTest, Quadrants)
{
    const Interval child(-5.0, 5.0);
    const std::vector<Interval> first = narrowed_angle({0.5, 1.0}, child, child);
    EXPECT_TRUE(fits(first[0], 0.0, 5.0));
    EXPECT_TRUE(fits(first[1], 0.0, 5.0));
    const std::vector<Interval> second = narrowed_angle({2.0, 3.0}, child, child);
    EXPECT_TRUE(fits(second[0], 0.0, 5.0));
    EXPECT_TRUE(fits(second[1], -5.0, 0.0));
    const std::vector<Interval> third = narrowed_angle({-3.0, -2.0}, child, child);
    EXPECT_TRUE(fits(third[0], -5.0, 0.0));
    EXPECT_TRUE(fits(third[1], -5.0, 0.0));
    EXPECT_TRUE(narrowed_angle({4.0, 5.0}, child, child)[0].is_empty());
}

TEST(NarrowingTest, AngleCut)
{
    const Interval child(-1.0, 1.0);
    const std::vector<Interval> found = narrowed_angle({3.0, 4.0}, child, child);
    EXPECT_TRUE(holds(found[0], 0.0, 0.14));
    EXPECT_TRUE(within(found[0], 0.0, 0.15));
    EXPECT_TRUE(fits(found[1], -1.0, 0.0));
}

TEST(NarrowingTest, AngleSlope)
{
    const std::vector<Interval> found =
        narrowed_angle(Interval::point(std::atan(2.0)), {1.0, 9.0}, {1.0, 2.0});
    EXPECT_TRUE(fits(found[0], 2.0, 4.0));
    EXPECT_TRUE(fits(found[1], 1.0, 2.0));
}
