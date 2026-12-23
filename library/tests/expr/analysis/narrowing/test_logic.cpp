#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "expr/graph/node.hpp"
#include "narrowed.hpp"
#include "sampling.hpp"
#include "tolerances.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Interval;
using biyos::kInfinity;
using biyos::Operator;
using biyos::Real;
using biyos::shifted;
using biyos::test::compare_tolerances;
using biyos::test::exact;
using biyos::test::fits;
using biyos::test::narrowed_child;
using biyos::test::narrowed_children;
using biyos::test::operator_graph;
using biyos::test::Parameters;

constexpr Interval kTrue{1.0, 1.0};
constexpr Interval kFalse{0.0, 0.0};
constexpr Interval kUnknown{0.0, 1.0};
constexpr Interval kUnit{0.0, 1.0};
constexpr Interval kWide{-5.0, 5.0};
constexpr Real kBand = 0.5;

std::vector<Interval> compared(Operator op, Interval node, Interval a, Interval b)
{
    return narrowed_children(op, node, {a, b});
}

std::vector<Interval> banded(Operator op, Interval node, Interval a, Interval b)
{
    const biyos::Graph graph = operator_graph(op, Parameters{});
    return narrowed_children(graph, node, {a, b}, compare_tolerances(kBand, 0.0));
}

bool is_true(Interval condition)
{
    return condition.lower() > 0.0 && !condition.is_empty();
}

bool is_false(Interval condition)
{
    return condition.upper() <= 0.0 && !condition.is_empty();
}

bool is_unknown(Interval condition)
{
    return condition.lower() <= 0.0 && condition.upper() > 0.0;
}

}

TEST(NarrowingTest, And)
{
    const std::vector<Interval> both = compared(Operator::And, kTrue, kUnknown, kUnknown);
    EXPECT_TRUE(is_true(both[0]) && is_true(both[1]));
    const std::vector<Interval> open = compared(Operator::And, kFalse, kUnknown, kUnknown);
    EXPECT_TRUE(is_unknown(open[0]) && is_unknown(open[1]));
    const std::vector<Interval> second = compared(Operator::And, kFalse, kTrue, kUnknown);
    EXPECT_TRUE(is_true(second[0]) && is_false(second[1]));
    const std::vector<Interval> undecided = compared(Operator::And, kUnknown, kTrue, kUnknown);
    EXPECT_TRUE(is_true(undecided[0]) && is_unknown(undecided[1]));
    EXPECT_TRUE(compared(Operator::And, kFalse, kTrue, kTrue)[0].is_empty());
    EXPECT_TRUE(compared(Operator::And, kTrue, kFalse, kUnknown)[1].is_empty());
}

TEST(NarrowingTest, Or)
{
    const std::vector<Interval> both = compared(Operator::Or, kFalse, kUnknown, kUnknown);
    EXPECT_TRUE(is_false(both[0]) && is_false(both[1]));
    const std::vector<Interval> open = compared(Operator::Or, kTrue, kUnknown, kUnknown);
    EXPECT_TRUE(is_unknown(open[0]) && is_unknown(open[1]));
    const std::vector<Interval> second = compared(Operator::Or, kTrue, kFalse, kUnknown);
    EXPECT_TRUE(is_false(second[0]) && is_true(second[1]));
    EXPECT_TRUE(compared(Operator::Or, kTrue, kFalse, kFalse)[0].is_empty());
}

TEST(NarrowingTest, Not)
{
    EXPECT_TRUE(is_false(narrowed_child(Operator::Not, kTrue, kUnknown)));
    EXPECT_TRUE(is_true(narrowed_child(Operator::Not, kFalse, kUnknown)));
    EXPECT_TRUE(is_unknown(narrowed_child(Operator::Not, kUnknown, kUnknown)));
    EXPECT_TRUE(narrowed_child(Operator::Not, kTrue, kTrue).is_empty());
}

TEST(NarrowingTest, Condition)
{
    EXPECT_TRUE(is_true(narrowed_child(Operator::Not, {-3.0, 0.5}, kUnknown)));
    EXPECT_TRUE(is_false(narrowed_child(Operator::Not, {0.5, 3.0}, kUnknown)));
    EXPECT_TRUE(narrowed_child(Operator::Not, {0.25, 0.75}, kUnknown).is_empty());
}

TEST(NarrowingTest, Order)
{
    const std::vector<Interval> below = compared(Operator::LessEqual, kTrue, kWide, {-1.0, 1.0});
    EXPECT_TRUE(exact(below[1], -1.0, 1.0));
    EXPECT_LE(below[0].upper(), 1.0 + kBand);
    EXPECT_GE(below[0].upper(), 1.0);
    const std::vector<Interval> above = compared(Operator::LessEqual, kFalse, kWide, kUnit);
    EXPECT_GE(above[0].lower(), 0.0);
    EXPECT_LE(above[0].lower(), kBand);
    const std::vector<Interval> open = compared(Operator::LessEqual, kUnknown, kWide, kUnit);
    EXPECT_TRUE(exact(open[0], -5.0, 5.0));
    EXPECT_TRUE(exact(open[1], 0.0, 1.0));
    EXPECT_TRUE(compared(Operator::LessEqual, kTrue, {3.0, 4.0}, kUnit)[0].is_empty());
}

TEST(NarrowingTest, OrderBand)
{
    const Interval high(0.0, 4.0);
    const Interval low(-4.0, 1.0);
    const std::vector<Interval> held = banded(Operator::LessEqual, kTrue, high, low);
    EXPECT_TRUE(fits(held[0], 0.0, 1.5));
    EXPECT_TRUE(fits(held[1], -0.5, 1.0));
    const std::vector<Interval> failed = banded(Operator::LessEqual, kFalse, low, high);
    EXPECT_TRUE(fits(failed[0], 0.5, 1.0));
    EXPECT_TRUE(exact(failed[1], 0.0, shifted(kBand, -1)));
    const std::vector<Interval> mirrored = banded(Operator::GreaterEqual, kTrue, low, high);
    EXPECT_TRUE(fits(mirrored[0], -0.5, 1.0));
    EXPECT_TRUE(fits(mirrored[1], 0.0, 1.5));
}

TEST(NarrowingTest, StrictOrder)
{
    const Interval high(0.0, 4.0);
    const Interval low(-4.0, 1.0);
    const std::vector<Interval> less = banded(Operator::Less, kTrue, high, low);
    EXPECT_TRUE(exact(less[0], 0.0, shifted(kBand, -1)));
    EXPECT_TRUE(fits(less[1], 0.5, 1.0));
    const std::vector<Interval> greater = banded(Operator::Greater, kTrue, low, high);
    EXPECT_TRUE(fits(greater[0], 0.5, 1.0));
    EXPECT_TRUE(exact(greater[1], 0.0, shifted(kBand, -1)));
}

TEST(NarrowingTest, Equality)
{
    const std::vector<Interval> equal = banded(Operator::Equal, kTrue, kWide, {1.0, 2.0});
    EXPECT_TRUE(fits(equal[0], 0.5, 2.5));
    const std::vector<Interval> unequal = banded(Operator::Equal, kFalse, kWide, {1.0, 2.0});
    EXPECT_TRUE(exact(unequal[0], -5.0, 5.0));
    const std::vector<Interval> cut = banded(Operator::NotEqual, kTrue, {1.0, 4.0}, {1.0, 1.0});
    EXPECT_TRUE(fits(cut[0], 1.5, 4.0));
    const std::vector<Interval> same = banded(Operator::NotEqual, kFalse, kWide, {1.0, 2.0});
    EXPECT_TRUE(fits(same[0], 0.5, 2.5));
}

TEST(NarrowingTest, BranchTaken)
{
    const Interval node(1.0, 2.0);
    const std::vector<Interval> then = narrowed_children(Operator::If, node, {kTrue, kWide, kWide});
    EXPECT_TRUE(is_true(then[0]));
    EXPECT_TRUE(exact(then[1], 1.0, 2.0));
    EXPECT_TRUE(exact(then[2], -5.0, 5.0));
    const std::vector<Interval> other =
        narrowed_children(Operator::If, node, {kFalse, kWide, kWide});
    EXPECT_TRUE(is_false(other[0]));
    EXPECT_TRUE(exact(other[1], -5.0, 5.0));
    EXPECT_TRUE(exact(other[2], 1.0, 2.0));
}

TEST(NarrowingTest, BranchOpen)
{
    const std::vector<Interval> found =
        narrowed_children(Operator::If, {1.0, 2.0}, {kUnknown, kWide, kWide});
    EXPECT_TRUE(is_unknown(found[0]));
    EXPECT_TRUE(exact(found[1], -5.0, 5.0));
    EXPECT_TRUE(exact(found[2], -5.0, 5.0));
}

TEST(NarrowingTest, BranchRefuted)
{
    const Interval node(1.0, 2.0);
    const Interval far(7.0, 8.0);
    const std::vector<Interval> then =
        narrowed_children(Operator::If, node, {kUnknown, kWide, far});
    EXPECT_TRUE(is_true(then[0]));
    EXPECT_TRUE(exact(then[1], 1.0, 2.0));
    EXPECT_TRUE(exact(then[2], 7.0, 8.0));
    const std::vector<Interval> other =
        narrowed_children(Operator::If, node, {kUnknown, far, kWide});
    EXPECT_TRUE(is_false(other[0]));
    EXPECT_TRUE(exact(other[1], 7.0, 8.0));
    EXPECT_TRUE(exact(other[2], 1.0, 2.0));
    EXPECT_TRUE(narrowed_children(Operator::If, node, {kUnknown, far, far})[0].is_empty());
    EXPECT_TRUE(narrowed_children(Operator::If, node, {kTrue, far, kWide})[0].is_empty());
}

TEST(NarrowingTest, EmptyBranch)
{
    const Interval node(-kInfinity, 2.0);
    const std::vector<Interval> found =
        narrowed_children(Operator::If, node, {kUnknown, Interval::empty(), kWide});
    EXPECT_TRUE(is_false(found[0]));
    EXPECT_TRUE(exact(found[2], -5.0, 2.0));
    const std::vector<Interval> none =
        narrowed_children(Operator::If, node, {Interval::empty(), kWide, kWide});
    EXPECT_TRUE(none[0].is_empty());
}
