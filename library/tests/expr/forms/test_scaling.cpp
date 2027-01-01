#include "core/numbers.hpp"
#include "expr/forms/canonical.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "graphs.hpp"
#include "parts.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Graph;
using biyos::kNoRemainder;
using biyos::Offset;
using biyos::Operator;
using biyos::Parts;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::test::bits;
using biyos::test::constant;
using biyos::test::expect_linear;
using biyos::test::expect_quadratic;
using biyos::test::expect_term;
using biyos::test::expect_whole;
using biyos::test::ids;
using biyos::test::parts_of;
using biyos::test::power;
using biyos::test::powers;
using biyos::test::product;
using biyos::test::sum;
using biyos::test::unary;
using biyos::test::variables;

constexpr Real kHuge = 1e200;
constexpr Real kTiny = 1e-200;
constexpr Real kNearTwo = 2.0000000000000004;

Offset scaled(Graph &graph, Real factor, Offset base)
{
    return sum(graph, 0.0, {base}, {factor});
}

}

TEST(CanonicalTest, ScaledFactor)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset twice = scaled(graph, 2.0, x[0]);
    const Offset third = scaled(graph, 3.0, x[1]);
    const Offset itself = product(graph, 1.0, {twice, x[0]});
    const Offset pair = product(graph, 1.0, {twice, third});
    const Offset outer = unary(graph, Operator::Negation, itself);
    const Offset mixed = product(graph, 0.5, {twice, product(graph, 4.0, {x[1]})});
    expect_term(graph, itself, {.row = 0, .column = 0, .coefficient = 2.0});
    expect_term(graph, pair, {.row = 0, .column = 1, .coefficient = 6.0});
    expect_term(graph, outer, {.row = 0, .column = 0, .coefficient = -2.0});
    expect_term(graph, mixed, {.row = 0, .column = 1, .coefficient = 4.0});
    expect_term(graph, scaled(graph, 5.0, pair), {.row = 0, .column = 1, .coefficient = 30.0});
}

TEST(CanonicalTest, ScaledConstant)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset three = constant(graph, 3.0);
    const Offset root = product(graph, 1.0, {scaled(graph, 4.0, x), three});
    const Parts parts = parts_of(graph, root);
    expect_linear(parts, {{.variable = 0, .coefficient = 12.0}});
    EXPECT_EQ(parts.remainder, kNoRemainder);
}

TEST(CanonicalTest, ScaledUnit)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    for (const Offset unit : powers(graph, x, 1.0))
    {
        for (const Offset factor : powers(graph, scaled(graph, 4.0, unit), 1.0))
        {
            const Offset root = product(graph, 1.0, {factor, unit});
            expect_term(graph, root, {.row = 0, .column = 0, .coefficient = 4.0});
        }
    }
}

TEST(CanonicalTest, ScaledChain)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset twice = scaled(graph, 2.0, x[0]);
    const Offset opposite = unary(graph, Operator::Negation, twice);
    const Offset chained = product(graph, 3.0, {scaled(graph, 0.5, opposite)});
    const Offset root = product(graph, 1.0, {chained, x[1]});
    expect_term(graph, root, {.row = 0, .column = 1, .coefficient = -3.0});
}

TEST(CanonicalTest, ScaledShared)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset fourth = scaled(graph, 4.0, x[0]);
    const Offset pair = scaled(graph, 3.0, product(graph, 1.0, {x[0], x[1]}));
    const Offset wave = unary(graph, Operator::Sin, fourth);
    const Offset cosine = unary(graph, Operator::Cos, pair);
    const Offset square = product(graph, 1.0, {fourth, fourth});
    const std::vector<Offset> terms{fourth, square, pair, wave, cosine};
    const Offset root = sum(graph, 0.0, terms, {2.0, 0.5, 1.0, 1.0, 1.0});
    const Parts parts = parts_of(graph, root);
    expect_linear(parts, {{.variable = 0, .coefficient = 8.0}});
    expect_quadratic(parts,
                     {
                         {.row = 0, .column = 0, .coefficient = 8.0},
                         {.row = 0, .column = 1, .coefficient = 3.0},
                     });
    ASSERT_NE(parts.remainder, kNoRemainder);
    EXPECT_EQ(ids(graph.children(parts.remainder)), (std::vector<Offset>{wave, cosine}));
}

TEST(CanonicalTest, ScaledRounding)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset root = product(graph, 1.0, {scaled(graph, 0.1, x), scaled(graph, 0.3, x)});
    const Parts parts = parts_of(graph, root);
    ASSERT_EQ(parts.quadratic.size(), 1U);
    EXPECT_EQ(bits(parts.quadratic.front().coefficient), bits(0.1 * 0.3));
}

TEST(CanonicalTest, ScaledAlike)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset summed = scaled(graph, 0.1, scaled(graph, 0.7, x[0]));
    const Offset multiplied = product(graph, 0.1, {product(graph, 0.7, {x[0]})});
    for (const Real weight : {1.0, 0.3, kTiny})
    {
        const Parts left = parts_of(graph, scaled(graph, weight, summed));
        const Parts right = parts_of(graph, scaled(graph, weight, multiplied));
        ASSERT_EQ(left.linear.size(), 1U);
        ASSERT_EQ(right.linear.size(), 1U);
        EXPECT_EQ(bits(left.linear.front().coefficient), bits(right.linear.front().coefficient));
    }
}

TEST(CanonicalTest, ScaledZero)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset none = scaled(graph, 0.0, x[0]);
    const Offset huge = scaled(graph, kHuge, x[1]);
    const QuadraticTerm wanted{.row = 0, .column = 1, .coefficient = 0.0};
    expect_term(graph, product(graph, 1.0, {none, x[1]}), wanted);
    expect_term(graph, product(graph, 0.0, {huge, x[0]}), wanted);
}

TEST(CanonicalTest, ScaledRange)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    for (const Real factor : {kHuge, kTiny, 1e-160})
    {
        const Offset left = scaled(graph, factor, x[0]);
        const Offset right = scaled(graph, factor, x[1]);
        const Offset pair = product(graph, 1.0, {left, right});
        const Offset outer = product(graph, factor, {left, x[1]});
        for (const Offset term : {pair, outer})
        {
            expect_whole(parts_of(graph, term), term);
            const Offset root = sum(graph, 0.0, {x[0], term}, {1.0, 1.0});
            const Parts parts = parts_of(graph, root);
            expect_linear(parts, {{.variable = 0, .coefficient = 1.0}});
            EXPECT_TRUE(parts.quadratic.empty());
            EXPECT_EQ(parts.remainder, term);
        }
    }
}

TEST(CanonicalTest, ScaledWeight)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    for (const Real factor : {kHuge, kTiny, 1e-160})
    {
        const Offset shared = scaled(graph, factor, x[0]);
        const Offset wave = unary(graph, Operator::Sin, shared);
        const Offset root = sum(graph, 0.0, {shared, wave, x[1]}, {factor, 1.0, 1.0});
        const Parts parts = parts_of(graph, root);
        expect_linear(parts, {{.variable = 1, .coefficient = 1.0}});
        ASSERT_NE(parts.remainder, kNoRemainder);
        EXPECT_EQ(ids(graph.children(parts.remainder)), (std::vector<Offset>{shared, wave}));
    }
    const Offset restored = scaled(graph, kTiny, scaled(graph, kHuge, x[0]));
    const Parts parts = parts_of(graph, scaled(graph, kTiny, restored));
    expect_linear(parts, {{.variable = 0, .coefficient = kTiny}});
    EXPECT_EQ(parts.remainder, kNoRemainder);
}

TEST(CanonicalTest, ScaledKept)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset fourth = scaled(graph, 4.0, x[0]);
    const Offset shifted = sum(graph, 1.0, {x[0]}, {1.0});
    const Offset wide = sum(graph, 0.0, {x[0], x[1]}, {1.0, 1.0});
    const Offset wave = unary(graph, Operator::Sin, x[0]);
    const Offset fifth = scaled(graph, 5.0, wave);
    for (const std::vector<Offset> &factors : std::vector<std::vector<Offset>>{
             {fourth, shifted},
             {fourth, wide},
             {fourth, wave},
             {fourth, fifth},
             {fourth, x[1], x[2]},
             {fourth, fourth, fourth},
         })
    {
        const Offset root = product(graph, 1.0, factors);
        const Offset size = graph.size();
        expect_whole(parts_of(graph, root), root);
        EXPECT_EQ(graph.size(), size);
    }
}

TEST(CanonicalTest, ScaledCancels)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset left = product(graph, 1.0, {scaled(graph, 4.0, x[0]), x[1]});
    const Offset right = product(graph, 1.0, {x[1], scaled(graph, -4.0, x[0])});
    const Offset root = sum(graph, 0.0, {left, right}, {1.0, 1.0});
    expect_term(graph, root, {.row = 0, .column = 1, .coefficient = 0.0});
}

TEST(CanonicalTest, SquaredScale)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset twice = scaled(graph, 2.0, x);
    const Offset opposite = unary(graph, Operator::Negation, x);
    const Offset sixth = product(graph, 3.0, {scaled(graph, -1.0, twice)});
    const Offset none = scaled(graph, 0.0, x);
    const auto square = [&graph](Offset base) { return power(graph, base, 2.0); };
    expect_term(graph, square(twice), {.row = 0, .column = 0, .coefficient = 4.0});
    expect_term(graph, square(opposite), {.row = 0, .column = 0, .coefficient = 1.0});
    expect_term(graph, square(sixth), {.row = 0, .column = 0, .coefficient = 36.0});
    expect_term(graph, square(none), {.row = 0, .column = 0, .coefficient = 0.0});
    for (const Offset unit : powers(graph, twice, 1.0))
    {
        expect_term(graph, square(unit), {.row = 0, .column = 0, .coefficient = 4.0});
    }
    const Offset outer = scaled(graph, -0.5, square(twice));
    expect_term(graph, outer, {.row = 0, .column = 0, .coefficient = -2.0});
}

TEST(CanonicalTest, SquaredConstant)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 1);
    const Offset six = product(graph, 2.0, {constant(graph, 3.0)});
    const Offset root = sum(graph, 0.0, {power(graph, six, 2.0), x[0]}, {1.0, 1.0});
    const Parts parts = parts_of(graph, root);
    EXPECT_DOUBLE_EQ(parts.constant, 36.0);
    expect_linear(parts, {{.variable = 0, .coefficient = 1.0}});
    EXPECT_EQ(parts.remainder, kNoRemainder);
}

TEST(CanonicalTest, SquaredKept)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset twice = scaled(graph, 2.0, x[0]);
    const std::vector<Offset> bases{
        sum(graph, 1.0, {twice}, {1.0}),
        sum(graph, 0.0, {twice, x[1]}, {1.0, 1.0}),
        scaled(graph, 2.0, unary(graph, Operator::Sin, x[0])),
        product(graph, 2.0, {x[0], x[1]}),
        scaled(graph, kHuge, x[0]),
        scaled(graph, kTiny, x[0]),
    };
    for (const Offset base : bases)
    {
        const Offset root = power(graph, base, 2.0);
        expect_whole(parts_of(graph, root), root);
    }
    const Offset small = power(graph, scaled(graph, 1e-80, x[0]), 2.0);
    const Offset faded = scaled(graph, kTiny, small);
    expect_whole(parts_of(graph, faded), faded);
    for (const Real exponent : {kNearTwo, 1.5, 3.0})
    {
        const Offset root = power(graph, twice, exponent);
        expect_whole(parts_of(graph, root), root);
    }
}
