#include "core/numbers.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/identity.hpp"
#include "expr/graph/node.hpp"
#include "graphs.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <span>
#include <vector>

using biyos::Graph;
using biyos::is_identity;
using biyos::Offset;
using biyos::Operator;
using biyos::Real;
using biyos::unwrapped;
using biyos::test::binary;
using biyos::test::constant;
using biyos::test::power;
using biyos::test::powers;
using biyos::test::unary;

TEST(IdentityTest, UnitPower)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    for (const Offset node : powers(graph, x, 1.0))
    {
        EXPECT_TRUE(is_identity(graph, node));
        EXPECT_EQ(unwrapped(graph, node), x);
    }
}

TEST(IdentityTest, Neighbours)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    std::vector<Offset> others;
    for (const Real exponent : {std::nextafter(1.0, 0.0), std::nextafter(1.0, 2.0), 2.0})
    {
        const std::vector<Offset> beside = powers(graph, x, exponent);
        others.insert(others.end(), beside.begin(), beside.end());
    }
    for (const Real exponent : {0.0, -1.0})
    {
        others.push_back(power(graph, x, exponent));
        others.push_back(binary(graph, Operator::Power, x, constant(graph, exponent)));
    }
    for (const Offset node : others)
    {
        EXPECT_FALSE(is_identity(graph, node)) << node;
        EXPECT_EQ(unwrapped(graph, node), node);
    }
}

TEST(IdentityTest, Operators)
{
    Graph graph;
    const Offset x = graph.add_variable(1);
    const Offset one = constant(graph, 1.0);
    const Offset sum = graph.add_sum(1.0, std::array{x}, std::array{1.0});
    const Offset product = graph.add(Operator::Product, 1.0, std::span(&x, 1));
    const Offset unit = binary(graph, Operator::Power, one, x);
    const Offset moving = binary(graph, Operator::Power, x, sum);
    for (const Offset node : {x, one, sum, product, unit, moving})
    {
        EXPECT_FALSE(is_identity(graph, node));
        EXPECT_EQ(unwrapped(graph, node), node);
    }
}

TEST(IdentityTest, Chain)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    Offset top = unary(graph, Operator::Exp, x);
    const Offset base = top;
    for (int k = 0; k < 3; ++k)
    {
        top = powers(graph, top, 1.0).back();
        top = powers(graph, top, 1.0).front();
    }
    EXPECT_EQ(unwrapped(graph, top), base);
    const Offset square = power(graph, top, 2.0);
    EXPECT_EQ(unwrapped(graph, square), square);
}
