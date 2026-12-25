#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/narrowing/parts.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "narrowed.hpp"
#include "tolerances.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <vector>

namespace
{

using biyos::Graph;
using biyos::Interval;
using biyos::kInfinity;
using biyos::Offset;
using biyos::Operator;
using biyos::Real;
using biyos::narrowing::cofactor;
using biyos::test::default_tolerances;
using biyos::test::exact;
using biyos::test::fits;
using biyos::test::narrowed_children;
using biyos::test::same;

constexpr std::size_t kTerms = 3;
constexpr Interval kReals = Interval::entire();
constexpr Interval kOne{1.0, 1.0};
constexpr std::array kEnds{-kInfinity, -3.0, -1.0, -1e-200, -0.0, 0.0, 1e-200, 1.0, 1.1, kInfinity};

struct Linear
{
    Real constant;
    std::array<Real, kTerms> weights;
};

std::vector<Interval> narrowed_terms(const Linear &linear,
                                     Interval node,
                                     const std::vector<Interval> &children)
{
    Graph graph;
    std::array<Offset, kTerms> terms{};
    for (std::size_t k = 0; k < kTerms; ++k)
    {
        terms[k] = graph.add_variable(static_cast<biyos::Index>(k));
    }
    graph.add_sum(linear.constant, terms, linear.weights);
    return narrowed_children(graph, node, children, default_tolerances());
}

std::vector<Interval> ranges()
{
    std::vector<Interval> found{Interval::empty()};
    for (const Real lower : kEnds)
    {
        for (const Real upper : kEnds)
        {
            found.emplace_back(lower, upper);
        }
    }
    return found;
}

std::vector<Interval> narrowed_product(Interval node, Interval x, Interval y)
{
    return narrowed_children(Operator::Product, node, {x, y, kOne});
}

}

TEST(NarrowingTest, Sum)
{
    Graph graph;
    const std::array terms{graph.add_variable(0), graph.add_variable(1)};
    graph.add_sum(0.0, terms, std::array{1.0, 1.0});
    const std::vector<Interval> children{kReals, Interval(1.0, 2.0)};
    const Interval zero(0.0, 0.0);
    const std::vector<Interval> found =
        narrowed_children(graph, zero, children, default_tolerances());
    EXPECT_TRUE(exact(found[0], -2.0, -1.0));
    EXPECT_TRUE(exact(found[1], 1.0, 2.0));
}

TEST(NarrowingTest, WeightedSum)
{
    const Linear linear{.constant = 1.0, .weights = {2.0, -4.0, 0.0}};
    const std::vector<Interval> children{kReals, Interval(0.0, 5.0), Interval(5.0, 6.0)};
    const std::vector<Interval> found = narrowed_terms(linear, {1.0, 7.0}, children);
    EXPECT_TRUE(fits(found[0], 0.0, 13.0));
    EXPECT_TRUE(fits(found[1], 0.0, 5.0));
    EXPECT_TRUE(exact(found[2], 5.0, 6.0));
}

TEST(NarrowingTest, NegativeWeight)
{
    const Linear linear{.constant = 0.0, .weights = {-1.0, -4.0, 1.0}};
    const std::vector<Interval> children{Interval(1.0, 1.0), kReals, Interval(0.0, 0.0)};
    const std::vector<Interval> found = narrowed_terms(linear, {3.0, 7.0}, children);
    EXPECT_TRUE(fits(found[1], -2.0, -1.0));
}

TEST(NarrowingTest, ZeroWeight)
{
    const Linear linear{.constant = 1.0, .weights = {0.0, 0.0, 0.0}};
    const std::vector<Interval> children{kReals, Interval(0.0, 5.0), kOne};
    const std::vector<Interval> held = narrowed_terms(linear, {0.0, 2.0}, children);
    const std::vector<Interval> missed = narrowed_terms(linear, {2.0, 3.0}, children);
    EXPECT_TRUE(exact(held[0], -kInfinity, kInfinity));
    EXPECT_TRUE(exact(held[1], 0.0, 5.0));
    EXPECT_TRUE(missed[0].is_empty());
}

TEST(NarrowingTest, UnboundedTerm)
{
    const Linear linear{.constant = 0.0, .weights = {1.0, 1.0, 1.0}};
    const Interval zero(0.0, 0.0);
    const Interval first(1.0, 2.0);
    const Interval last(3.0, 4.0);
    const std::vector<Interval> one = narrowed_terms(linear, zero, {first, kReals, last});
    EXPECT_TRUE(exact(one[0], 1.0, 2.0));
    EXPECT_TRUE(fits(one[1], -6.0, -4.0));
    EXPECT_TRUE(exact(one[2], 3.0, 4.0));
    const std::vector<Interval> two = narrowed_terms(linear, zero, {kReals, kReals, last});
    EXPECT_TRUE(exact(two[0], -kInfinity, kInfinity));
    EXPECT_TRUE(exact(two[1], -kInfinity, kInfinity));
}

TEST(NarrowingTest, PointFactor)
{
    const std::vector<Interval> intervals = ranges();
    for (const Real factor : kEnds)
    {
        const Interval whole = Interval::point(factor);
        for (const Interval node : intervals)
        {
            for (const Interval child : intervals)
            {
                EXPECT_TRUE(same(cofactor(node, factor, child), cofactor(node, whole, child)));
            }
        }
    }
}

TEST(NarrowingTest, InfeasibleSum)
{
    const Linear linear{.constant = 0.0, .weights = {1.0, 1.0, 1.0}};
    const std::vector<Interval> found = narrowed_terms(linear, {5.0, 6.0}, {kOne, kOne, kOne});
    for (const Interval child : found)
    {
        EXPECT_TRUE(child.is_empty());
    }
}

TEST(NarrowingTest, Product)
{
    const std::vector<Interval> found = narrowed_product({4.0, 8.0}, kReals, {1.0, 2.0});
    EXPECT_TRUE(fits(found[0], 2.0, 8.0));
    EXPECT_TRUE(fits(found[1], 1.0, 2.0));
}

TEST(NarrowingTest, ProductPole)
{
    const Interval across(-1.0, 1.0);
    EXPECT_TRUE(exact(narrowed_product(kOne, {-9.0, 9.0}, across)[0], -9.0, 9.0));
    EXPECT_TRUE(fits(narrowed_product(kOne, {-0.5, 9.0}, across)[0], 1.0, 9.0));
    EXPECT_TRUE(fits(narrowed_product(kOne, {-9.0, 0.5}, across)[0], -9.0, -1.0));
    EXPECT_TRUE(narrowed_product(kOne, {-0.5, 0.5}, across)[0].is_empty());
}

TEST(NarrowingTest, ProductZero)
{
    const Interval child(-9.0, 9.0);
    const std::vector<Interval> held = narrowed_product({0.0, 1.0}, child, {0.0, 1.0});
    EXPECT_TRUE(exact(held[0], -9.0, 9.0));
    EXPECT_TRUE(narrowed_product({1.0, 2.0}, child, {0.0, 0.0})[0].is_empty());
}

TEST(NarrowingTest, ProductConstant)
{
    Graph graph;
    const std::array factors{graph.add_variable(0), graph.add_variable(1)};
    graph.add(Operator::Product, -2.0, factors);
    const std::vector<Interval> children{kReals, Interval(1.0, 2.0)};
    const std::vector<Interval> found =
        narrowed_children(graph, {4.0, 8.0}, children, default_tolerances());
    EXPECT_TRUE(fits(found[0], -4.0, -1.0));
}

TEST(NarrowingTest, Negation)
{
    const std::vector<Interval> found =
        narrowed_children(Operator::Negation, {1.0, 2.0}, {Interval(-1.5, 9.0)});
    EXPECT_TRUE(exact(found[0], -1.5, -1.0));
}

TEST(NarrowingTest, Quotient)
{
    const std::vector<Interval> above =
        narrowed_children(Operator::Division, {2.0, 3.0}, {kReals, Interval(1.0, 2.0)});
    EXPECT_TRUE(fits(above[0], 2.0, 6.0));
    const std::vector<Interval> below =
        narrowed_children(Operator::Division, {2.0, 4.0}, {Interval(8.0, 12.0), kReals});
    EXPECT_TRUE(fits(below[1], 2.0, 6.0));
}

TEST(NarrowingTest, QuotientPole)
{
    const Interval ratio(-1.0, 1.0);
    const std::vector<Interval> both =
        narrowed_children(Operator::Division, ratio, {kOne, Interval(-9.0, 9.0)});
    EXPECT_TRUE(exact(both[1], -9.0, 9.0));
    const std::vector<Interval> right =
        narrowed_children(Operator::Division, ratio, {kOne, Interval(-0.5, 9.0)});
    EXPECT_TRUE(fits(right[1], 1.0, 9.0));
    const std::vector<Interval> none =
        narrowed_children(Operator::Division, ratio, {kOne, Interval(0.0, 0.0)});
    EXPECT_TRUE(none[0].is_empty());
    EXPECT_TRUE(none[1].is_empty());
}

TEST(NarrowingTest, Max)
{
    const Interval node(2.0, 3.0);
    const Interval low(0.0, 1.0);
    const Interval wide(-5.0, 9.0);
    const std::vector<Interval> one = narrowed_children(Operator::Max, node, {low, wide, low});
    EXPECT_TRUE(exact(one[0], 0.0, 1.0));
    EXPECT_TRUE(exact(one[1], 2.0, 3.0));
    const std::vector<Interval> two = narrowed_children(Operator::Max, node, {low, wide, wide});
    EXPECT_TRUE(exact(two[1], -5.0, 3.0));
    EXPECT_TRUE(exact(two[2], -5.0, 3.0));
    const std::vector<Interval> none = narrowed_children(Operator::Max, node, {low, low, low});
    EXPECT_TRUE(none[0].is_empty());
}

TEST(NarrowingTest, Min)
{
    const Interval node(-3.0, -2.0);
    const Interval high(-1.0, 0.0);
    const Interval wide(-9.0, 5.0);
    const std::vector<Interval> one = narrowed_children(Operator::Min, node, {high, wide, high});
    EXPECT_TRUE(exact(one[0], -1.0, 0.0));
    EXPECT_TRUE(exact(one[1], -3.0, -2.0));
    const std::vector<Interval> two = narrowed_children(Operator::Min, node, {high, wide, wide});
    EXPECT_TRUE(exact(two[1], -3.0, 5.0));
    const std::vector<Interval> none = narrowed_children(Operator::Min, node, {high, high, high});
    EXPECT_TRUE(none[0].is_empty());
}
