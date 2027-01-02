#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/narrowing/arithmetic.hpp"
#include "expr/analysis/narrowing/parts.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "narrowed.hpp"
#include "random.hpp"
#include "tolerances.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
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
using biyos::narrowing::idle;
using biyos::test::default_tolerances;
using biyos::test::Engine;
using biyos::test::exact;
using biyos::test::fits;
using biyos::test::narrowed_children;
using biyos::test::pick;
using biyos::test::same;
using biyos::test::unit;

constexpr std::size_t kTerms = 3;
constexpr Interval kReals = Interval::entire();
constexpr Interval kOne{1.0, 1.0};
constexpr Interval kUnit{0.0, 1.0};
constexpr Interval kAbove{0.0, kInfinity};
constexpr Interval kBelow{-kInfinity, 0.0};
constexpr int kSums = 20000;
constexpr std::array kEnds{-kInfinity, -3.0, -1.0, -1e-200, -0.0, 0.0, 1e-200, 1.0, 1.1, kInfinity};

struct Linear
{
    Real constant;
    std::array<Real, kTerms> weights;
};

constexpr Linear kPlain{.constant = 0.0, .weights = {1.0, 1.0, 1.0}};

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

bool is_idle(const Linear &linear, Interval node, const std::vector<Interval> &children)
{
    return idle(node, linear.constant, linear.weights, children);
}

bool unmoved(const Linear &linear, Interval node, const std::vector<Interval> &children)
{
    return std::ranges::equal(narrowed_terms(linear, node, children), children, same);
}

Real scaled(Engine &engine)
{
    constexpr std::array kScales{0.0, 1e-3, 1.0, 1e8, 0x1p53};
    return kScales[pick(engine, kScales.size())] * (2.0 * unit(engine) - 1.0);
}

Interval range_of(Engine &engine)
{
    const Real lower = scaled(engine);
    const Real width = std::abs(scaled(engine));
    return {pick(engine, 8) == 0 ? -kInfinity : lower,
            pick(engine, 8) == 0 ? kInfinity : lower + width};
}

Interval node_near(Engine &engine, const Linear &linear, const std::vector<Interval> &children)
{
    constexpr std::array kShares{0.0, 0.5, 1.0, 1.0, 1.0, 1.5};
    Interval total = Interval::point(linear.constant);
    Real widest = 0.0;
    for (std::size_t k = 0; k < kTerms; ++k)
    {
        const Interval term = children[k] * linear.weights[k];
        total = total + term;
        widest = (std::max)(widest, term.upper() - term.lower());
    }
    const Real lower = total.upper() - kShares[pick(engine, kShares.size())] * widest;
    const Real upper = total.lower() + kShares[pick(engine, kShares.size())] * widest;
    return {pick(engine, 2) == 0 ? -kInfinity : lower, pick(engine, 2) == 0 ? kInfinity : upper};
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

TEST(NarrowingTest, IdleSum)
{
    const std::vector<Interval> children{kUnit, kUnit, kOne};
    EXPECT_TRUE(is_idle(kPlain, {1.0, 3.0}, children));
    EXPECT_TRUE(is_idle(kPlain, {1.5, 2.5}, children));
    EXPECT_TRUE(is_idle(kPlain, {-kInfinity, 2.5}, children));
    EXPECT_TRUE(is_idle(kPlain, kReals, children));
    EXPECT_FALSE(is_idle(kPlain, {1.0, 1.5}, children));
    EXPECT_FALSE(is_idle(kPlain, {2.5, 3.0}, children));
    EXPECT_FALSE(is_idle(kPlain, {4.0, 5.0}, children));
    const Linear weighted{.constant = 10.0, .weights = {-2.0, 3.0, 0.0}};
    EXPECT_TRUE(is_idle(weighted, {9.5, 11.5}, children));
    EXPECT_FALSE(is_idle(weighted, {10.5, 11.5}, children));
    EXPECT_FALSE(is_idle(weighted, {9.5, 10.5}, children));
}

TEST(NarrowingTest, IdleUnbounded)
{
    EXPECT_TRUE(is_idle(kPlain, {-kInfinity, 5.0}, {kUnit, kUnit, kBelow}));
    EXPECT_FALSE(is_idle(kPlain, {-kInfinity, -1.0}, {kUnit, kUnit, kBelow}));
    EXPECT_FALSE(is_idle(kPlain, {-kInfinity, 5.0}, {kUnit, kUnit, kAbove}));
    EXPECT_FALSE(is_idle(kPlain, {-kInfinity, 5.0}, {kUnit, kUnit, kReals}));
    EXPECT_TRUE(is_idle(kPlain, {-5.0, kInfinity}, {kUnit, kUnit, kAbove}));
    EXPECT_TRUE(is_idle(kPlain, {0.0, 0.0}, {kUnit, kReals, kReals}));
    EXPECT_FALSE(is_idle(kPlain, {0.0, 0.0}, {kUnit, kBelow, kBelow}));
}

TEST(NarrowingTest, IdleEmpty)
{
    const Interval none = Interval::empty();
    EXPECT_FALSE(is_idle(kPlain, kReals, {kUnit, kUnit, none}));
    EXPECT_FALSE(is_idle(kPlain, {0.0, 0.0}, {kReals, kReals, none}));
    EXPECT_FALSE(is_idle(kPlain, {0.0, 0.0}, {kReals, none, none}));
    EXPECT_FALSE(is_idle(kPlain, none, {kUnit, kUnit, kUnit}));
    EXPECT_FALSE(is_idle(kPlain, none, {kUnit, kReals, kReals}));
}

TEST(NarrowingTest, IdleRounding)
{
    const Linear linear{.constant = 1.0, .weights = {1.0, 1.0, 1.0}};
    const Interval large = Interval::point(0x1p53);
    const std::vector<Interval> children{kUnit, large, -large};
    const Interval node(-kInfinity, 1.5);
    EXPECT_FALSE(is_idle(linear, node, children));
    EXPECT_FALSE(unmoved(linear, node, children));
    const Linear single{.constant = -1.0, .weights = {1.0, 0.0, 0.0}};
    const std::vector<Interval> wide{{0.0, 0x1p53 + 4.0}, kOne, kOne};
    EXPECT_FALSE(is_idle(single, {-kInfinity, 0x1p53 + 2.0}, wide));
    EXPECT_TRUE(is_idle(single, {-kInfinity, 0x1p53 + 64.0}, wide));
}

TEST(NarrowingTest, IdleLost)
{
    const std::vector<Real> weights(64, 1.0);
    const std::vector<Interval> children(weights.size(), Interval(0x1p-53, 0x1p-52));
    EXPECT_FALSE(idle({-kInfinity, 1.0 + 0x1p-48}, 1.0, weights, children));
    EXPECT_TRUE(idle({-kInfinity, 1.0 + 0x1p-44}, 1.0, weights, children));
}

TEST(NarrowingTest, IdleSampled)
{
    Engine engine(20270101);
    int left = 0;
    for (int k = 0; k < kSums; ++k)
    {
        const Linear linear{.constant = scaled(engine),
                            .weights = {scaled(engine), scaled(engine), scaled(engine)}};
        const std::vector<Interval> children{range_of(engine), range_of(engine), range_of(engine)};
        const Interval node = node_near(engine, linear, children);
        if (is_idle(linear, node, children))
        {
            ++left;
            EXPECT_TRUE(unmoved(linear, node, children)) << "sum " << k;
        }
    }
    EXPECT_GT(left, kSums / 10);
    EXPECT_LT(left, kSums);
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
