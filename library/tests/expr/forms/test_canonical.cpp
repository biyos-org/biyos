#include "core/numbers.hpp"
#include "expr/forms/canonical.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "expr/graph/uses.hpp"
#include "graphs.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace
{

using biyos::Bits;
using biyos::Graph;
using biyos::Index;
using biyos::kNoRemainder;
using biyos::LinearTerm;
using biyos::Offset;
using biyos::Operator;
using biyos::Parts;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::split;
using biyos::Uses;
using biyos::test::binary;
using biyos::test::powers;
using biyos::test::refusal;

constexpr Real kHuge = 1e200;
constexpr Real kLargest = 1e308;
constexpr Real kTiny = 1e-200;
constexpr Real kSubnormal = 1e-310;
constexpr Real kNearTwo = 2.0000000000000004;
constexpr Real kNearOne = 1.0000000000000002;
constexpr Real kAbsorber = 0x1p54;
constexpr Index kDepth = 100000;

Bits bits(Real value)
{
    return std::bit_cast<Bits>(value);
}

std::vector<Bits> bits(std::span<const Real> values)
{
    std::vector<Bits> words;
    for (const Real value : values)
    {
        words.push_back(bits(value));
    }
    return words;
}

std::vector<Offset> ids(std::span<const Offset> nodes)
{
    return {nodes.begin(), nodes.end()};
}

void expect_values(std::span<const Real> found, const std::vector<Real> &wanted)
{
    ASSERT_EQ(found.size(), wanted.size());
    for (std::size_t k = 0; k < wanted.size(); ++k)
    {
        EXPECT_DOUBLE_EQ(found[k], wanted[k]);
    }
}

void expect_linear(const Parts &parts, const std::vector<LinearTerm> &wanted)
{
    ASSERT_EQ(parts.linear.size(), wanted.size());
    for (std::size_t k = 0; k < wanted.size(); ++k)
    {
        EXPECT_EQ(parts.linear[k].variable, wanted[k].variable);
        EXPECT_DOUBLE_EQ(parts.linear[k].coefficient, wanted[k].coefficient);
    }
}

void expect_quadratic(const Parts &parts, const std::vector<QuadraticTerm> &wanted)
{
    ASSERT_EQ(parts.quadratic.size(), wanted.size());
    for (std::size_t k = 0; k < wanted.size(); ++k)
    {
        EXPECT_EQ(parts.quadratic[k].row, wanted[k].row);
        EXPECT_EQ(parts.quadratic[k].column, wanted[k].column);
        EXPECT_DOUBLE_EQ(parts.quadratic[k].coefficient, wanted[k].coefficient);
    }
}

void expect_alike(const Parts &found, const Parts &wanted)
{
    expect_linear(found, wanted.linear);
    expect_quadratic(found, wanted.quadratic);
    EXPECT_DOUBLE_EQ(found.constant, wanted.constant);
    EXPECT_EQ(found.remainder, wanted.remainder);
}

void expect_whole(const Parts &parts, Offset node)
{
    EXPECT_EQ(parts.remainder, node);
    EXPECT_DOUBLE_EQ(parts.constant, 0.0);
    EXPECT_TRUE(parts.linear.empty());
    EXPECT_TRUE(parts.quadratic.empty());
}

Parts parts_of(Graph &graph, Offset node)
{
    const Uses uses(graph);
    return split(graph, uses, std::span(&node, 1)).front();
}

Offset constant(Graph &graph, Real value)
{
    return graph.add(Operator::Constant, value, {});
}

Offset unary(Graph &graph, Operator op, Offset child)
{
    return graph.add(op, std::span(&child, 1));
}

Offset product(Graph &graph, Real coefficient, const std::vector<Offset> &factors)
{
    return graph.add(Operator::Product, coefficient, factors);
}

Offset power(Graph &graph, Offset base, Real exponent)
{
    return graph.add(Operator::ConstantPower, exponent, std::span(&base, 1));
}

Offset sum(Graph &graph,
           Real constant,
           const std::vector<Offset> &terms,
           const std::vector<Real> &weights)
{
    return graph.add_sum(constant, terms, weights);
}

std::vector<Offset> unit_powers(Graph &graph, Offset base)
{
    std::vector<Offset> units = powers(graph, base, 1.0);
    units.push_back(power(graph, power(graph, units[1], 1.0), 1.0));
    return units;
}

std::vector<Offset> variables(Graph &graph, Index n)
{
    std::vector<Offset> nodes;
    for (Index k = 0; k < n; ++k)
    {
        nodes.push_back(graph.add_variable(k));
    }
    return nodes;
}

void expect_wrapped(Graph &graph, Offset x, Offset node)
{
    const Offset root = sum(graph, 0.0, {x, node}, {1.0, 1.0});
    const Parts parts = parts_of(graph, root);
    expect_linear(parts, {{.variable = graph.variable(x), .coefficient = 1.0}});
    ASSERT_NE(parts.remainder, kNoRemainder);
    EXPECT_NE(parts.remainder, node);
    EXPECT_EQ(ids(graph.children(parts.remainder)), std::vector<Offset>{node});
    const Offset size = graph.size();
    expect_whole(parts_of(graph, parts.remainder), parts.remainder);
    EXPECT_EQ(graph.size(), size);
}

void expect_pair(Graph &graph, Offset node, Real coefficient)
{
    const Offset size = graph.size();
    const Parts parts = parts_of(graph, node);
    expect_quadratic(parts, {{.row = 0, .column = 1, .coefficient = coefficient}});
    EXPECT_DOUBLE_EQ(parts.constant, 0.0);
    EXPECT_TRUE(parts.linear.empty());
    EXPECT_EQ(parts.remainder, kNoRemainder);
    EXPECT_EQ(graph.size(), size);
}

void expect_pairs(Graph &graph, const std::vector<Offset> &roots, Real coefficient)
{
    const Uses uses(graph);
    const std::vector<Parts> parts = split(graph, uses, roots);
    ASSERT_EQ(parts.size(), roots.size());
    for (const Parts &part : parts)
    {
        ASSERT_EQ(part.quadratic.size(), 1U);
        ASSERT_DOUBLE_EQ(part.quadratic.front().coefficient, coefficient);
        ASSERT_EQ(part.remainder, kNoRemainder);
    }
}

Offset deep_negation(Graph &graph, Offset node)
{
    for (Index k = 0; k < kDepth; ++k)
    {
        node = unary(graph, Operator::Negation, node);
    }
    return node;
}

}

TEST(CanonicalTest, Constant)
{
    Graph graph;
    const Offset lone = constant(graph, 2.5);
    const Parts single = parts_of(graph, lone);
    EXPECT_DOUBLE_EQ(single.constant, 2.5);
    EXPECT_EQ(single.remainder, kNoRemainder);
    const Offset x = graph.add_variable(0);
    const Offset three = constant(graph, 3.0);
    const Offset root = sum(graph, 4.0, {three, x}, {2.0, 1.0});
    const Parts parts = parts_of(graph, root);
    EXPECT_DOUBLE_EQ(parts.constant, 10.0);
    expect_linear(parts, {{.variable = 0, .coefficient = 1.0}});
}

TEST(CanonicalTest, Linear)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset scaled = product(graph, 2.0, {x[1]});
    const Offset four = constant(graph, 4.0);
    const Offset factored = product(graph, 1.0, {four, x[2]});
    const Offset root = sum(graph, 0.0, {x[0], scaled, factored}, {3.0, 1.0, -1.0});
    const Offset size = graph.size();
    const Parts parts = parts_of(graph, root);
    expect_linear(parts,
                  {
                      {.variable = 0, .coefficient = 3.0},
                      {.variable = 1, .coefficient = 2.0},
                      {.variable = 2, .coefficient = -4.0},
                  });
    EXPECT_TRUE(parts.quadratic.empty());
    EXPECT_EQ(parts.remainder, kNoRemainder);
    EXPECT_EQ(graph.size(), size);
}

TEST(CanonicalTest, Quadratic)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 4);
    const Offset itself = product(graph, 1.0, {x[0], x[0]});
    const Offset pair = product(graph, 2.0, {x[0], x[1]});
    const Offset three = constant(graph, 3.0);
    const Offset reversed = product(graph, 1.0, {x[3], three, x[0]});
    const Offset square = power(graph, x[2], 2.0);
    const Offset root = sum(graph, 0.0, {itself, pair, reversed, square}, {-1.0, 1.0, 1.0, 5.0});
    const Parts parts = parts_of(graph, root);
    expect_quadratic(parts,
                     {
                         {.row = 0, .column = 0, .coefficient = -1.0},
                         {.row = 0, .column = 1, .coefficient = 2.0},
                         {.row = 0, .column = 3, .coefficient = 3.0},
                         {.row = 2, .column = 2, .coefficient = 5.0},
                     });
    EXPECT_TRUE(parts.linear.empty());
    EXPECT_EQ(parts.remainder, kNoRemainder);
}

TEST(CanonicalTest, Remainder)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset exponential = unary(graph, Operator::Exp, x);
    const Offset root = sum(graph, 0.0, {exponential, x}, {1.0, 3.0});
    const Offset size = graph.size();
    const Parts parts = parts_of(graph, root);
    expect_linear(parts, {{.variable = 0, .coefficient = 3.0}});
    EXPECT_EQ(parts.remainder, exponential);
    EXPECT_EQ(graph.size(), size);
}

TEST(CanonicalTest, SquareKept)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset inner = sum(graph, 0.0, {x[0], x[1]}, {1.0, 1.0});
    const Offset square = power(graph, inner, 2.0);
    const Offset cube = power(graph, x[0], 3.0);
    const Offset signed_square = graph.add(Operator::SignPower, 2.0, std::span(&x[0], 1));
    const Offset size = graph.size();
    expect_whole(parts_of(graph, square), square);
    expect_whole(parts_of(graph, cube), cube);
    expect_whole(parts_of(graph, signed_square), signed_square);
    EXPECT_EQ(graph.size(), size);
}

TEST(CanonicalTest, WideSquare)
{
    Graph graph;
    const Index n = 100;
    const std::vector<Offset> x = variables(graph, n);
    const std::vector<Real> weights(x.size(), 0.5);
    const Offset inner = sum(graph, 1.0, x, weights);
    const Offset square = power(graph, inner, 2.0);
    const Offset twice = product(graph, 1.0, {inner, inner});
    const Offset y = graph.add_variable(n);
    const Offset root = sum(graph, 0.0, {square, twice, y}, {1.0, 1.0, 1.0});
    const Offset size = graph.size();
    const Parts parts = parts_of(graph, root);
    expect_linear(parts, {{.variable = n, .coefficient = 1.0}});
    EXPECT_TRUE(parts.quadratic.empty());
    ASSERT_EQ(graph.size(), size + 1);
    EXPECT_EQ(ids(graph.children(parts.remainder)), (std::vector<Offset>{square, twice}));
}

TEST(CanonicalTest, ProductKept)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 4);
    const Offset cubic = product(graph, 1.0, {x[0], x[1], x[2]});
    const Offset exponential = unary(graph, Operator::Exp, x[1]);
    const Offset mixed = product(graph, 2.0, {x[0], exponential});
    const Offset left = sum(graph, 0.0, {x[0], x[1]}, {1.0, 1.0});
    const Offset right = sum(graph, 0.0, {x[0], x[2]}, {1.0, 1.0});
    const Offset sums = product(graph, 1.0, {left, right});
    for (const Offset node : {cubic, mixed, sums})
    {
        expect_whole(parts_of(graph, node), node);
        const Offset root = sum(graph, 0.0, {x[3], node}, {1.0, 1.0});
        const Offset size = graph.size();
        const Parts parts = parts_of(graph, root);
        expect_linear(parts, {{.variable = 3, .coefficient = 1.0}});
        EXPECT_EQ(parts.remainder, node);
        EXPECT_EQ(graph.size(), size);
    }
}

TEST(CanonicalTest, UnaryKept)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const std::vector<Operator> unary_operators{
        Operator::Exp,
        Operator::Log,
        Operator::Sqrt,
        Operator::Sin,
        Operator::Cos,
        Operator::Tan,
        Operator::Abs,
        Operator::Asin,
        Operator::Acos,
        Operator::Atan,
        Operator::Sinh,
        Operator::Cosh,
        Operator::Tanh,
        Operator::Asinh,
        Operator::Acosh,
        Operator::Atanh,
        Operator::Entropy,
        Operator::Erf,
    };
    for (const Operator op : unary_operators)
    {
        const Offset node = unary(graph, op, x[0]);
        const Offset root = sum(graph, 0.0, {node, x[1]}, {1.0, 1.0});
        const Parts parts = parts_of(graph, root);
        expect_linear(parts, {{.variable = 1, .coefficient = 1.0}});
        EXPECT_EQ(parts.remainder, node);
    }
}

TEST(CanonicalTest, PiecewiseKept)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const std::array points{-1.0, 2.0};
    const Offset pwl = graph.add_piecewise_linear(points, points);
    const Offset inner = sum(graph, 1.0, {x[0], x[1]}, {2.0, 1.0});
    const Offset node = graph.add_piecewise(pwl, std::span(&inner, 1));
    expect_whole(parts_of(graph, node), node);
    const Offset root = sum(graph, 0.0, {node, x[2]}, {1.0, 1.0});
    const Offset size = graph.size();
    const Parts parts = parts_of(graph, root);
    expect_linear(parts, {{.variable = 2, .coefficient = 1.0}});
    EXPECT_EQ(parts.remainder, node);
    EXPECT_EQ(graph.size(), size);
}

TEST(CanonicalTest, NoRemainder)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset pair = product(graph, 2.0, {x[1], x[2]});
    const Offset root = sum(graph, 3.0, {x[0], pair}, {1.0, 1.0});
    const Offset size = graph.size();
    const Parts parts = parts_of(graph, root);
    EXPECT_DOUBLE_EQ(parts.constant, 3.0);
    expect_linear(parts, {{.variable = 0, .coefficient = 1.0}});
    expect_quadratic(parts, {{.row = 1, .column = 2, .coefficient = 2.0}});
    EXPECT_EQ(parts.remainder, kNoRemainder);
    EXPECT_EQ(graph.size(), size);
}

TEST(CanonicalTest, NodeReturned)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset exponential = unary(graph, Operator::Exp, x[0]);
    const Offset sine = unary(graph, Operator::Sin, x[1]);
    const Offset root = sum(graph, 0.0, {exponential, sine}, {2.0, 1.0});
    const Offset size = graph.size();
    expect_whole(parts_of(graph, root), root);
    expect_whole(parts_of(graph, exponential), exponential);
    EXPECT_EQ(graph.size(), size);
}

TEST(CanonicalTest, SplitAgain)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset exponential = unary(graph, Operator::Exp, x[1]);
    const Offset sine = unary(graph, Operator::Sin, x[2]);
    const Offset root = sum(graph, 5.0, {x[0], exponential, sine}, {1.0, 2.0, -1.0});
    const Parts parts = parts_of(graph, root);
    ASSERT_NE(parts.remainder, kNoRemainder);
    EXPECT_EQ(ids(graph.children(parts.remainder)), (std::vector<Offset>{exponential, sine}));
    expect_values(graph.coefficients(parts.remainder), {2.0, -1.0});
    EXPECT_DOUBLE_EQ(graph.constant(parts.remainder), 0.0);
    const Offset size = graph.size();
    expect_whole(parts_of(graph, parts.remainder), parts.remainder);
    EXPECT_EQ(graph.size(), size);
}

TEST(CanonicalTest, SharedAlone)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset exponential = unary(graph, Operator::Exp, x[2]);
    const Offset shared = sum(graph, 0.0, {x[1], exponential}, {1.0, 1.0});
    const Offset negated_sum = sum(graph, 0.0, {x[1], exponential}, {1.0, 1.0});
    const Offset negated = unary(graph, Operator::Negation, negated_sum);
    const Offset scaled_sum = sum(graph, 0.0, {x[1], exponential}, {1.0, 1.0});
    const Offset scaled = product(graph, 3.0, {scaled_sum});
    for (const Offset node : {shared, negated, scaled})
    {
        unary(graph, Operator::Sin, node);
        expect_wrapped(graph, x[0], node);
    }
}

TEST(CanonicalTest, NearSquare)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset near = power(graph, x[0], kNearTwo);
    const Offset root = sum(graph, 0.0, {near, x[1]}, {1.0, 1.0});
    const Parts parts = parts_of(graph, root);
    expect_linear(parts, {{.variable = 1, .coefficient = 1.0}});
    EXPECT_TRUE(parts.quadratic.empty());
    EXPECT_EQ(parts.remainder, near);
}

TEST(CanonicalTest, NearUnit)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset exponential = unary(graph, Operator::Exp, x[0]);
    const Offset root = sum(graph, 0.0, {exponential, x[1]}, {kNearOne, 1.0});
    const Parts parts = parts_of(graph, root);
    ASSERT_NE(parts.remainder, kNoRemainder);
    EXPECT_NE(parts.remainder, exponential);
    EXPECT_EQ(ids(graph.children(parts.remainder)), std::vector<Offset>{exponential});
    EXPECT_EQ(bits(graph.coefficients(parts.remainder)), std::vector{bits(kNearOne)});
}

TEST(CanonicalTest, Overflow)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset huge = constant(graph, kHuge);
    const Offset scaled = product(graph, kHuge, {x[0]});
    const Offset pair = product(graph, kHuge, {x[0], x[1]});
    const Offset exponential = unary(graph, Operator::Exp, x[0]);
    for (const Offset term : {huge, scaled, pair})
    {
        const Offset root = sum(graph, 0.0, {term, exponential, x[1]}, {kHuge, 1.0, 1.0});
        const Parts parts = parts_of(graph, root);
        EXPECT_DOUBLE_EQ(parts.constant, 0.0);
        expect_linear(parts, {{.variable = 1, .coefficient = 1.0}});
        EXPECT_TRUE(parts.quadratic.empty());
        ASSERT_NE(parts.remainder, kNoRemainder);
        EXPECT_EQ(ids(graph.children(parts.remainder)), (std::vector<Offset>{term, exponential}));
        expect_values(graph.coefficients(parts.remainder), {kHuge, 1.0});
    }
    const Offset largest = constant(graph, kLargest);
    const Offset root = sum(graph, kLargest, {largest, exponential, x[1]}, {1.0, 1.0, 1.0});
    const Offset size = graph.size();
    expect_whole(parts_of(graph, root), root);
    EXPECT_EQ(graph.size(), size);
}

TEST(CanonicalTest, UnitPower)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset first = power(graph, x[0], 2.0);
    const Offset second = power(graph, x[1], 2.0);
    const Offset pair = product(graph, 1.5, {x[0], power(graph, x[1], 1.0)});
    const Offset root = sum(graph, 0.0, {first, second, pair}, {1.0, 1.0, 1.0});
    const Offset size = graph.size();
    const Parts parts = parts_of(graph, root);
    expect_quadratic(parts,
                     {
                         {.row = 0, .column = 0, .coefficient = 1.0},
                         {.row = 0, .column = 1, .coefficient = 1.5},
                         {.row = 1, .column = 1, .coefficient = 1.0},
                     });
    EXPECT_TRUE(parts.linear.empty());
    EXPECT_EQ(parts.remainder, kNoRemainder);
    EXPECT_EQ(graph.size(), size);
}

TEST(CanonicalTest, UnitPlaces)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    for (const Offset unit : unit_powers(graph, x[0]))
    {
        expect_linear(parts_of(graph, unit), {{.variable = 0, .coefficient = 1.0}});
        const Offset negated = unary(graph, Operator::Negation, unit);
        expect_linear(parts_of(graph, negated), {{.variable = 0, .coefficient = -1.0}});
        const Offset weighted = sum(graph, 0.0, {unit}, {3.0});
        expect_linear(parts_of(graph, weighted), {{.variable = 0, .coefficient = 3.0}});
        const Offset scaled = product(graph, 5.0, {unit});
        expect_linear(parts_of(graph, scaled), {{.variable = 0, .coefficient = 5.0}});
        const Offset pair = product(graph, 2.0, {x[1], unit});
        expect_quadratic(parts_of(graph, pair), {{.row = 0, .column = 1, .coefficient = 2.0}});
        const Offset square = power(graph, unit, 2.0);
        expect_quadratic(parts_of(graph, square), {{.row = 0, .column = 0, .coefficient = 1.0}});
        for (const Offset node : {unit, negated, weighted, scaled, pair, square})
        {
            EXPECT_EQ(parts_of(graph, node).remainder, kNoRemainder);
        }
    }
    for (const Offset unit : unit_powers(graph, constant(graph, 4.0)))
    {
        const Offset scaled = product(graph, 0.5, {unit, x[1]});
        expect_linear(parts_of(graph, scaled), {{.variable = 1, .coefficient = 2.0}});
        EXPECT_DOUBLE_EQ(parts_of(graph, unit).constant, 4.0);
    }
}

TEST(CanonicalTest, UnitBase)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset logarithm = unary(graph, Operator::Log, x[0]);
    for (const Offset unit : unit_powers(graph, logarithm))
    {
        const Offset root = sum(graph, 0.0, {unit, x[1]}, {1.0, 1.0});
        const Offset size = graph.size();
        expect_whole(parts_of(graph, unit), logarithm);
        const Parts parts = parts_of(graph, root);
        expect_linear(parts, {{.variable = 1, .coefficient = 1.0}});
        EXPECT_EQ(parts.remainder, logarithm);
        EXPECT_EQ(graph.size(), size);
    }
}

TEST(CanonicalTest, UnitOpened)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset exponential = unary(graph, Operator::Exp, x[1]);
    const Offset inner = sum(graph, 1.0, {x[0], exponential}, {4.0, 1.0});
    const Offset unit = power(graph, inner, 1.0);
    const Offset root = product(graph, 0.5, {unit});
    const Parts parts = parts_of(graph, root);
    EXPECT_DOUBLE_EQ(parts.constant, 0.5);
    expect_linear(parts, {{.variable = 0, .coefficient = 2.0}});
    ASSERT_NE(parts.remainder, kNoRemainder);
    EXPECT_EQ(ids(graph.children(parts.remainder)), std::vector<Offset>{exponential});
    unary(graph, Operator::Sin, inner);
    unary(graph, Operator::Cos, unit);
    const Parts lone = parts_of(graph, unit);
    EXPECT_DOUBLE_EQ(lone.constant, 1.0);
    expect_linear(lone, {{.variable = 0, .coefficient = 4.0}});
    EXPECT_EQ(lone.remainder, exponential);
}

TEST(CanonicalTest, UnitShared)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset exponential = unary(graph, Operator::Exp, x[2]);
    const Offset once = sum(graph, 0.0, {x[1], exponential}, {1.0, 1.0});
    const Offset twice = sum(graph, 0.0, {x[1], exponential}, {1.0, 1.0});
    const Offset unit = power(graph, once, 1.0);
    unary(graph, Operator::Sin, unit);
    unary(graph, Operator::Sin, power(graph, twice, 1.0));
    const Offset other = power(graph, twice, 1.0);
    for (const auto &[node, kept] : {std::array{unit, once}, std::array{other, twice}})
    {
        const Offset root = sum(graph, 0.0, {x[0], node}, {1.0, 1.0});
        const Parts parts = parts_of(graph, root);
        expect_linear(parts, {{.variable = 0, .coefficient = 1.0}});
        ASSERT_NE(parts.remainder, kNoRemainder);
        EXPECT_EQ(graph.op(parts.remainder), Operator::Sum);
        EXPECT_EQ(ids(graph.children(parts.remainder)), std::vector<Offset>{kept});
    }
}

TEST(CanonicalTest, UnitNeighbours)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    std::vector<Offset> others{
        power(graph, x[0], 0.0),
        power(graph, x[0], -1.0),
        binary(graph, Operator::Power, x[0], x[1]),
    };
    for (const Real exponent : {std::nextafter(1.0, 0.0), kNearOne})
    {
        const std::vector<Offset> beside = powers(graph, x[0], exponent);
        others.insert(others.end(), beside.begin(), beside.end());
    }
    for (const Offset node : others)
    {
        expect_whole(parts_of(graph, node), node);
        const Offset root = sum(graph, 0.0, {node, x[1]}, {1.0, 1.0});
        const Parts parts = parts_of(graph, root);
        expect_linear(parts, {{.variable = 1, .coefficient = 1.0}});
        EXPECT_EQ(parts.remainder, node);
    }
}

TEST(CanonicalTest, MissingNode)
{
    Graph graph;
    graph.add_variable(0);
    EXPECT_EQ(refusal([&] { parts_of(graph, -1); }),
              "invalid argument: expression: node -1 is unknown");
    EXPECT_EQ(refusal([&] { parts_of(graph, 1); }),
              "invalid argument: expression: node 1 is unknown");
    EXPECT_EQ(graph.size(), 1);
}

TEST(CanonicalTest, Negation)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset exponential = unary(graph, Operator::Exp, x[1]);
    const Offset inner = sum(graph, 0.0, {x[0], exponential}, {1.0, 1.0});
    const Offset negated = unary(graph, Operator::Negation, inner);
    const Parts parts = parts_of(graph, negated);
    expect_linear(parts, {{.variable = 0, .coefficient = -1.0}});
    ASSERT_NE(parts.remainder, kNoRemainder);
    EXPECT_EQ(graph.op(parts.remainder), Operator::Sum);
    EXPECT_EQ(ids(graph.children(parts.remainder)), std::vector<Offset>{exponential});
    expect_values(graph.coefficients(parts.remainder), {-1.0});
    const Offset once = unary(graph, Operator::Negation, x[2]);
    const Offset twice = unary(graph, Operator::Negation, once);
    const Offset root = sum(graph, 0.0, {x[0], twice}, {1.0, 3.0});
    expect_linear(parts_of(graph, root),
                  {
                      {.variable = 0, .coefficient = 1.0},
                      {.variable = 2, .coefficient = 3.0},
                  });
}

TEST(CanonicalTest, ScaledSum)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset exponential = unary(graph, Operator::Exp, x[1]);
    const Offset inner = sum(graph, 1.0, {x[0], exponential}, {1.0, 1.0});
    const Offset two = constant(graph, 2.0);
    const Offset scaled = product(graph, 1.5, {two, inner});
    const Parts parts = parts_of(graph, scaled);
    EXPECT_DOUBLE_EQ(parts.constant, 3.0);
    expect_linear(parts, {{.variable = 0, .coefficient = 3.0}});
    ASSERT_NE(parts.remainder, kNoRemainder);
    EXPECT_EQ(ids(graph.children(parts.remainder)), std::vector<Offset>{exponential});
    expect_values(graph.coefficients(parts.remainder), {3.0});
}

TEST(CanonicalTest, InnerSum)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset exponential = unary(graph, Operator::Exp, x[2]);
    const Offset inner = sum(graph, 2.0, {x[1], exponential}, {4.0, 1.0});
    const Offset root = sum(graph, 1.0, {x[0], inner}, {1.0, 0.5});
    const Parts parts = parts_of(graph, root);
    EXPECT_DOUBLE_EQ(parts.constant, 2.0);
    expect_linear(parts,
                  {
                      {.variable = 0, .coefficient = 1.0},
                      {.variable = 1, .coefficient = 2.0},
                  });
    ASSERT_NE(parts.remainder, kNoRemainder);
    EXPECT_EQ(ids(graph.children(parts.remainder)), std::vector<Offset>{exponential});
    expect_values(graph.coefficients(parts.remainder), {0.5});
}

TEST(CanonicalTest, SharedSum)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset exponential = unary(graph, Operator::Exp, x[2]);
    const Offset shared = sum(graph, 1.0, {x[1], exponential}, {1.0, 1.0});
    unary(graph, Operator::Sin, shared);
    const Offset negated = unary(graph, Operator::Negation, x[1]);
    unary(graph, Operator::Cos, negated);
    const Offset single = unary(graph, Operator::Negation, x[2]);
    const Offset inner = sum(graph, 0.0, {x[0], exponential}, {1.0, 1.0});
    const Offset scaled = product(graph, 3.0, {inner});
    unary(graph, Operator::Tan, scaled);
    const std::vector<Offset> terms{shared, x[0], negated, single, scaled};
    const Offset root = sum(graph, 0.0, terms, {2.0, 1.0, 1.0, 1.0, 1.0});
    const Parts parts = parts_of(graph, root);
    EXPECT_DOUBLE_EQ(parts.constant, 0.0);
    expect_linear(parts,
                  {
                      {.variable = 0, .coefficient = 1.0},
                      {.variable = 2, .coefficient = -1.0},
                  });
    ASSERT_NE(parts.remainder, kNoRemainder);
    const std::vector<Offset> kept{shared, negated, scaled};
    EXPECT_EQ(ids(graph.children(parts.remainder)), kept);
    expect_values(graph.coefficients(parts.remainder), {2.0, 1.0, 1.0});
}

TEST(CanonicalTest, PushedAgain)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset exponential = unary(graph, Operator::Exp, x[1]);
    const Offset shared = sum(graph, 0.0, {x[2], exponential}, {1.0, 1.0});
    unary(graph, Operator::Sin, shared);
    const Offset inner = sum(graph, 0.0, {x[0], exponential, shared}, {1.0, 1.0, 1.0});
    const Offset negated = unary(graph, Operator::Negation, inner);
    const Parts parts = parts_of(graph, negated);
    expect_linear(parts, {{.variable = 0, .coefficient = -1.0}});
    ASSERT_NE(parts.remainder, kNoRemainder);
    const Offset size = graph.size();
    expect_whole(parts_of(graph, parts.remainder), parts.remainder);
    EXPECT_EQ(graph.size(), size);
}

TEST(CanonicalTest, ScaledOverflow)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset exponential = unary(graph, Operator::Exp, x[0]);
    const Offset inner = sum(graph, 0.0, {x[0], exponential}, {1.0, 1.0});
    const Offset scaled = product(graph, kHuge, {inner});
    const Offset wide = sum(graph, 0.0, {x[0], exponential}, {kHuge, 1.0});
    const Offset offset = sum(graph, kHuge, {exponential}, {1.0});
    for (const Offset term : {scaled, wide, offset})
    {
        const Offset negated = unary(graph, Operator::Negation, x[2]);
        const Offset root = sum(graph, 0.0, {term, x[1], negated}, {kHuge, 1.0, 1.0});
        const Parts parts = parts_of(graph, root);
        expect_linear(parts,
                      {
                          {.variable = 1, .coefficient = 1.0},
                          {.variable = 2, .coefficient = -1.0},
                      });
        ASSERT_NE(parts.remainder, kNoRemainder);
        EXPECT_EQ(ids(graph.children(parts.remainder)), std::vector<Offset>{term});
        expect_values(graph.coefficients(parts.remainder), {kHuge});
    }
}

TEST(CanonicalTest, SharedRoot)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset shared = sum(graph, -1.0, {x[0], x[1]}, {1.0, 1.0});
    unary(graph, Operator::Sin, shared);
    unary(graph, Operator::Cos, shared);
    const Parts parts = parts_of(graph, shared);
    EXPECT_DOUBLE_EQ(parts.constant, -1.0);
    expect_linear(parts,
                  {
                      {.variable = 0, .coefficient = 1.0},
                      {.variable = 1, .coefficient = 1.0},
                  });
    EXPECT_EQ(parts.remainder, kNoRemainder);
    const Offset pair = product(graph, 2.0, {x[0], x[1]});
    unary(graph, Operator::Cos, pair);
    const Parts square = parts_of(graph, pair);
    expect_quadratic(square, {{.row = 0, .column = 1, .coefficient = 2.0}});
    EXPECT_EQ(square.remainder, kNoRemainder);
}

TEST(CanonicalTest, LaterParent)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset exponential = unary(graph, Operator::Exp, x[1]);
    const Offset root = sum(graph, -1.0, {x[0], exponential}, {2.0, 1.0});
    const Parts before = parts_of(graph, root);
    unary(graph, Operator::Sin, root);
    const Parts after = parts_of(graph, root);
    expect_linear(before, {{.variable = 0, .coefficient = 2.0}});
    EXPECT_EQ(before.remainder, exponential);
    EXPECT_DOUBLE_EQ(after.constant, before.constant);
    expect_linear(after, before.linear);
    EXPECT_EQ(after.remainder, before.remainder);
}

TEST(CanonicalTest, OldParents)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Uses uses(graph);
    const Offset exponential = unary(graph, Operator::Exp, x);
    EXPECT_EQ(refusal([&] { split(graph, uses, std::span(&exponential, 1)); }),
              "invalid argument: expression: parents are older than node 1");
    EXPECT_EQ(graph.size(), 2);
}

TEST(CanonicalTest, Sorted)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset pair = product(graph, 1.0, {x[2], x[1]});
    const Offset square = power(graph, x[0], 2.0);
    const Offset root =
        sum(graph, 0.0, {x[2], pair, x[0], square, x[1]}, {1.0, 2.0, 3.0, 4.0, 5.0});
    const Parts parts = parts_of(graph, root);
    expect_linear(parts,
                  {
                      {.variable = 0, .coefficient = 3.0},
                      {.variable = 1, .coefficient = 5.0},
                      {.variable = 2, .coefficient = 1.0},
                  });
    expect_quadratic(parts,
                     {
                         {.row = 0, .column = 0, .coefficient = 4.0},
                         {.row = 1, .column = 2, .coefficient = 2.0},
                     });
}

TEST(CanonicalTest, PairAdded)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset pair = product(graph, 2.0, {x[0], x[1]});
    const Offset reversed = product(graph, 3.0, {x[1], x[0]});
    const Offset square = power(graph, x[0], 2.0);
    const Offset itself = product(graph, 1.0, {x[0], x[0]});
    const Offset root = sum(graph, 0.0, {pair, square, reversed, itself}, {1.0, 1.0, 1.0, -0.5});
    const Parts parts = parts_of(graph, root);
    expect_quadratic(parts,
                     {
                         {.row = 0, .column = 0, .coefficient = 0.5},
                         {.row = 0, .column = 1, .coefficient = 5.0},
                     });
}

TEST(CanonicalTest, VariableAdded)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset scaled = product(graph, 4.0, {x[0]});
    const Offset root = sum(graph, 0.0, {x[0], x[1], scaled, x[0]}, {1.0, 2.0, 1.0, -5.0});
    const Parts parts = parts_of(graph, root);
    expect_linear(parts,
                  {
                      {.variable = 0, .coefficient = 0.0},
                      {.variable = 1, .coefficient = 2.0},
                  });
}

TEST(CanonicalTest, AddedOverflow)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset exponential = unary(graph, Operator::Exp, x[0]);
    const Offset linear = sum(graph, 0.0, {x[0], exponential, x[0]}, {kLargest, 1.0, kLargest});
    expect_whole(parts_of(graph, linear), linear);
    const Offset pair = product(graph, kLargest, {x[0], x[1]});
    const Offset again = product(graph, kLargest, {x[1], x[0]});
    const Offset quadratic = sum(graph, 0.0, {pair, exponential, again}, {1.0, 1.0, 1.0});
    expect_whole(parts_of(graph, quadratic), quadratic);
}

TEST(CanonicalTest, StableOrder)
{
    Graph graph;
    const Index n = 16;
    const std::vector<Offset> x = variables(graph, n);
    const std::array<Real, 5> absorbed{kAbsorber, 1.0, 1.0, 1.0, -kAbsorber};
    std::vector<Offset> terms;
    std::vector<Real> weights;
    for (Index k = 1; k < n; ++k)
    {
        terms.push_back(x[static_cast<std::size_t>(k)]);
        weights.push_back(1.0);
        if (k % 3 == 0)
        {
            terms.push_back(x[0]);
            weights.push_back(absorbed[static_cast<std::size_t>(k / 3 - 1)]);
        }
    }
    const Offset root = sum(graph, 0.0, terms, weights);
    const Parts parts = parts_of(graph, root);
    ASSERT_EQ(parts.linear.size(), x.size());
    EXPECT_EQ(parts.linear[0].variable, 0);
    EXPECT_EQ(bits(parts.linear[0].coefficient), bits(0.0));
}

TEST(CanonicalTest, NestedProduct)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset three = constant(graph, 3.0);
    const Offset left = product(graph, 1.0, {product(graph, 1.0, {three, x[0]}), x[1]});
    const Offset right = product(graph, 1.0, {x[0], product(graph, 3.0, {x[1]})});
    const Offset both =
        product(graph, 0.5, {product(graph, 2.0, {x[0]}), product(graph, 3.0, {x[1]})});
    for (const Offset node : {left, right, both})
    {
        expect_pair(graph, node, 3.0);
    }
    const Offset scaled = product(graph, 1.0, {product(graph, 2.0, {x[0]}), three});
    expect_pair(graph, product(graph, 1.0, {scaled, x[1]}), 6.0);
    const Offset unit = power(graph, product(graph, 2.0, {x[0]}), 1.0);
    expect_pair(graph, product(graph, 1.0, {unit, x[1]}), 2.0);
    const Offset inner = product(graph, 1.0, {product(graph, 2.0, {x[0]}), x[1]});
    expect_pair(graph, sum(graph, 0.0, {inner}, {5.0}), 10.0);
}

TEST(CanonicalTest, NestedNegation)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset square = product(graph, 1.0, {product(graph, 2.0, {x[0]}), x[0]});
    const Parts parts = parts_of(graph, unary(graph, Operator::Negation, square));
    expect_quadratic(parts, {{.row = 0, .column = 0, .coefficient = -2.0}});
    EXPECT_EQ(parts.remainder, kNoRemainder);
    const Offset scaled = unary(graph, Operator::Negation, product(graph, 2.0, {x[0]}));
    expect_pair(graph, product(graph, 1.0, {scaled, x[1]}), -2.0);
    const Offset first = unary(graph, Operator::Negation, x[0]);
    const Offset second = unary(graph, Operator::Negation, x[1]);
    expect_pair(graph, product(graph, 4.0, {first, second}), 4.0);
    const Offset minus = unary(graph, Operator::Negation, constant(graph, 3.0));
    expect_pair(graph, product(graph, 1.0, {x[0], minus, x[1]}), -3.0);
}

TEST(CanonicalTest, NestedShared)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset scaled = product(graph, 2.0, {x[0]});
    const Offset pair = product(graph, 3.0, {x[0], x[1]});
    unary(graph, Operator::Sin, scaled);
    unary(graph, Operator::Cos, pair);
    expect_pair(graph, product(graph, 1.0, {scaled, x[1]}), 2.0);
    expect_pair(graph, product(graph, 2.0, {pair}), 6.0);
    const Offset twice = product(graph, 3.0, {x[0]});
    const Parts parts = parts_of(graph, product(graph, 1.0, {twice, twice}));
    expect_quadratic(parts, {{.row = 0, .column = 0, .coefficient = 9.0}});
    EXPECT_EQ(parts.remainder, kNoRemainder);
}

TEST(CanonicalTest, SharedNegation)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 3);
    const Offset negated = unary(graph, Operator::Negation, x[0]);
    unary(graph, Operator::Cos, negated);
    const Offset scaled = product(graph, 2.0, {negated});
    const std::vector<Offset> kept{
        product(graph, 1.0, {negated, x[1]}),
        product(graph, 1.0, {scaled, x[1]}),
    };
    for (const Offset node : kept)
    {
        expect_whole(parts_of(graph, node), node);
        const Parts parts = parts_of(graph, sum(graph, 0.0, {node, x[2]}, {1.0, 1.0}));
        expect_linear(parts, {{.variable = 2, .coefficient = 1.0}});
        EXPECT_EQ(parts.remainder, node);
    }
}

TEST(CanonicalTest, SharedDoubling)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    Offset unit = constant(graph, 1.0);
    for (Index k = 0; k < kDepth; ++k)
    {
        unit = product(graph, 1.0, {unit, unit});
    }
    expect_pair(graph, product(graph, 2.0, {unit, x[0], x[1]}), 2.0);
}

TEST(CanonicalTest, SharedDeep)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    Offset factor = x[0];
    for (Index k = 0; k < kDepth; ++k)
    {
        factor = product(graph, 1.0, {factor});
    }
    const std::vector<Offset> terms(kDepth, product(graph, 1.0, {factor, x[1]}));
    const std::vector<Real> weights(kDepth, 1.0);
    expect_pair(graph, sum(graph, 0.0, terms, weights), kDepth);
}

TEST(CanonicalTest, SharedRoots)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    std::vector<Offset> roots;
    Offset factor = x[0];
    for (Index k = 0; k < kDepth; ++k)
    {
        factor = product(graph, 1.0, {factor});
        roots.push_back(product(graph, 2.0, {factor, x[1]}));
    }
    expect_pairs(graph, roots, 2.0);
}

TEST(CanonicalTest, SharedWide)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    std::vector<Offset> factors(kDepth, constant(graph, 1.0));
    factors.push_back(x[0]);
    const Offset wide = product(graph, 1.0, factors);
    std::vector<Offset> roots;
    for (Index k = 0; k < kDepth; ++k)
    {
        roots.push_back(product(graph, 2.0, {wide, x[1]}));
    }
    expect_pairs(graph, roots, 2.0);
}

TEST(CanonicalTest, MixedRoots)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset scaled = product(graph, 1e-200, {x[0]});
    const Offset pair = product(graph, 1e200, {scaled, x[1]});
    const Offset negated = unary(graph, Operator::Negation, x[1]);
    const Offset closed = product(graph, 3.0, {x[0], negated});
    const Offset sine = unary(graph, Operator::Sin, pair);
    std::vector<Offset> roots{
        pair,
        negated,
        scaled,
        closed,
        product(graph, 1e-200, {scaled}),
        sum(graph, 1.0, {scaled, pair}, {1e200, -3.0}),
        sum(graph, 0.0, {scaled, sine}, {2.0, 1.0}),
        sum(graph, 0.0, {closed, pair}, {1.0, 0.5}),
        product(graph, 1.0, {negated, pair}),
    };
    std::vector<Parts> alone;
    for (const Offset root : roots)
    {
        alone.push_back(parts_of(graph, root));
    }
    for (int order = 0; order < 2; ++order)
    {
        const Uses uses(graph);
        const std::vector<Parts> together = split(graph, uses, roots);
        ASSERT_EQ(together.size(), alone.size());
        for (std::size_t k = 0; k < alone.size(); ++k)
        {
            expect_alike(together[k], alone[k]);
        }
        std::ranges::reverse(roots);
        std::ranges::reverse(alone);
    }
}

TEST(CanonicalTest, NestedRoot)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset left = product(graph, 1.0, {product(graph, 2.0, {x[0]}), x[1]});
    const Offset outer = product(graph, 2.0, {product(graph, 1.0, {x[0], x[1]})});
    for (const Offset node : {left, outer})
    {
        unary(graph, Operator::Sin, node);
        const Offset root = sum(graph, 0.0, {node}, {3.0});
        expect_pair(graph, root, 6.0);
    }
}

TEST(CanonicalTest, NestedKept)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 4);
    const Offset pair = product(graph, 1.0, {x[0], x[1]});
    const Offset exponential = unary(graph, Operator::Exp, x[0]);
    const Offset inner = sum(graph, 0.0, {x[0], x[1]}, {1.0, 1.0});
    const std::vector<Offset> kept{
        product(graph, 1.0, {pair, x[2]}),
        product(graph, 1.0, {product(graph, 2.0, {x[0]}), exponential}),
        product(graph, 1.0, {product(graph, 2.0, {inner}), x[2]}),
    };
    for (const Offset node : kept)
    {
        const Offset root = sum(graph, 0.0, {node, x[3]}, {1.0, 1.0});
        const Offset size = graph.size();
        expect_whole(parts_of(graph, node), node);
        const Parts parts = parts_of(graph, root);
        expect_linear(parts, {{.variable = 3, .coefficient = 1.0}});
        EXPECT_EQ(parts.remainder, node);
        EXPECT_EQ(graph.size(), size);
    }
}

TEST(CanonicalTest, NestedRange)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset huge = constant(graph, kHuge);
    const Offset infinite = product(graph, kHuge, {huge, x[0]});
    const Offset large = product(graph, kHuge, {x[0]});
    const Offset small = product(graph, kTiny, {x[0]});
    const std::vector<Offset> kept{
        product(graph, 1.0, {infinite, x[1]}),
        product(graph, kHuge, {large, x[1]}),
        product(graph, kTiny, {small, x[1]}),
        product(graph, 0.0, {infinite, x[1]}),
    };
    for (const Offset node : kept)
    {
        expect_whole(parts_of(graph, node), node);
    }
    expect_pair(graph, product(graph, 0.0, {huge, huge, x[0], x[1]}), 0.0);
    expect_pair(graph, product(graph, 0.0, {large, x[1]}), 0.0);
}

TEST(CanonicalTest, NestedWeight)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset left = product(graph, kHuge, {x[0]});
    const Offset right = product(graph, kHuge, {x[1]});
    const Offset pair = product(graph, kTiny, {left, right});
    expect_pair(graph, product(graph, kTiny, {pair}), 1.0);
    expect_pair(graph, sum(graph, 0.0, {pair}, {kTiny}), 1.0);
    const Offset subnormal = product(graph, kSubnormal, {x[0]});
    const Offset restored = product(graph, kHuge, {subnormal});
    const Parts parts = parts_of(graph, sum(graph, 0.0, {restored}, {kTiny}));
    expect_linear(parts, {{.variable = 0, .coefficient = kSubnormal}});
    EXPECT_EQ(parts.remainder, kNoRemainder);
}

TEST(CanonicalTest, Underflow)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset tiny = constant(graph, kTiny);
    const Offset exponential = unary(graph, Operator::Exp, x[0]);
    const std::vector<Offset> kept{
        product(graph, kTiny, {tiny, x[0]}),
        product(graph, kTiny, {x[0], tiny, x[1]}),
        product(graph, kTiny, {tiny, exponential}),
        product(graph, kTiny, {product(graph, kTiny, {x[0]})}),
        sum(graph, 0.0, {sum(graph, 0.0, {x[0]}, {kTiny})}, {kTiny}),
    };
    for (const Offset node : kept)
    {
        const Parts parts = parts_of(graph, sum(graph, 0.0, {node, x[1]}, {1.0, 1.0}));
        expect_linear(parts, {{.variable = 1, .coefficient = 1.0}});
        EXPECT_TRUE(parts.quadratic.empty());
        EXPECT_NE(parts.remainder, kNoRemainder);
    }
}

TEST(CanonicalTest, Subnormal)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset flat = product(graph, kSubnormal, {x[0], x[1]});
    const Offset nested = product(graph, 1.0, {product(graph, kSubnormal, {x[0]}), x[1]});
    const Offset opposite = unary(graph, Operator::Negation, product(graph, -kSubnormal, {x[0]}));
    for (const Offset node : {flat, nested, product(graph, 1.0, {opposite, x[1]})})
    {
        const Parts parts = parts_of(graph, node);
        ASSERT_EQ(parts.quadratic.size(), 1);
        EXPECT_EQ(bits(parts.quadratic.front().coefficient), bits(kSubnormal));
        EXPECT_EQ(parts.remainder, kNoRemainder);
    }
}

TEST(CanonicalTest, NestedDeep)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset plain = product(graph, 1.0, {deep_negation(graph, x[0]), x[1]});
    expect_pair(graph, plain, 1.0);
    const Offset exponential = unary(graph, Operator::Exp, x[1]);
    const Offset mixed = product(graph, 1.0, {exponential, deep_negation(graph, x[0])});
    expect_whole(parts_of(graph, mixed), mixed);
}
