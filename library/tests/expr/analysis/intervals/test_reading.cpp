#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/enclosure.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/reading.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "reference.hpp"
#include "sampling.hpp"
#include "tolerances.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace
{

using biyos::enclose;
using biyos::Graph;
using biyos::identical;
using biyos::Interval;
using biyos::kInfinity;
using biyos::kLargest;
using biyos::kTiniest;
using biyos::Operator;
using biyos::read;
using biyos::read_down;
using biyos::read_up;
using biyos::Reading;
using biyos::Real;
using biyos::scaled;
using biyos::test::default_tolerances;
using biyos::test::evaluate;
using biyos::test::exact;
using biyos::test::holds;
using biyos::test::operator_graph;
using biyos::test::Parameters;
using biyos::test::Point;
using biyos::test::same;
using biyos::test::within;

constexpr Point kPoint{1.3, -2.1, 0.9};
constexpr Point kUnits{1.0, 1.0, 1.0};
constexpr Point kHigh{1e150, 0.0, 0.0};

constexpr Parameters kTyped{
    .constant = 0.3,
    .weights = {0.1, 0.2, -0.7},
    .exponent = 1.7,
};

constexpr std::array kEnds{-kInfinity, -1.0, -0.3, -kTiniest, -0.0, 0.0, kTiniest, 1.0, kInfinity};

const std::array kConstants{
    Operator::Constant,
    Operator::Sum,
    Operator::Product,
    Operator::ConstantPower,
    Operator::SignPower,
};

Interval enclosed(const Graph &graph, const Point &point, Reading reading)
{
    const std::array box{Interval::point(point[0]),
                         Interval::point(point[1]),
                         Interval::point(point[2])};
    std::vector<Interval> nodes(static_cast<std::size_t>(graph.size()), Interval::entire());
    enclose(graph, box, default_tolerances(), nodes, reading);
    return nodes.back();
}

Real valued(const Graph &graph, const Point &point)
{
    std::vector<Real> values(static_cast<std::size_t>(graph.size()));
    evaluate(graph, point, values);
    return values.back();
}

Parameters moved(Real target)
{
    Parameters parameters = kTyped;
    parameters.constant = std::nextafter(parameters.constant, target);
    parameters.exponent = std::nextafter(parameters.exponent, target);
    for (Real &weight : parameters.weights)
    {
        weight = std::nextafter(weight, target);
    }
    return parameters;
}

void expect_same(Interval value, Real factor)
{
    for (const Reading reading : {Reading::Exact, Reading::Typed})
    {
        EXPECT_TRUE(same(scaled(value, factor, reading), read(factor, reading) * value));
    }
}

void expect_moved(Operator op, const Point &point)
{
    SCOPED_TRACE("operator " + std::to_string(static_cast<int>(op)));
    const Interval typed = enclosed(operator_graph(op, kTyped), point, Reading::Typed);
    const Real below = valued(operator_graph(op, moved(-kInfinity)), point);
    const Real above = valued(operator_graph(op, moved(kInfinity)), point);
    EXPECT_TRUE(holds(typed, below, below));
    EXPECT_TRUE(holds(typed, above, above));
}

}

TEST(ReadingTest, Number)
{
    const Real next = std::nextafter(0.3, 1.0);
    const Real previous = std::nextafter(0.3, 0.0);
    EXPECT_TRUE(exact(read(0.3, Reading::Typed), previous, next));
    EXPECT_TRUE(exact(read(-0.3, Reading::Typed), -next, -previous));
    EXPECT_TRUE(exact(read(0.3, Reading::Exact), 0.3, 0.3));
}

TEST(ReadingTest, Zero)
{
    EXPECT_TRUE(exact(read(0.0, Reading::Typed), 0.0, 0.0));
    EXPECT_TRUE(exact(read(-0.0, Reading::Typed), 0.0, 0.0));
    EXPECT_TRUE(exact(read(kTiniest, Reading::Typed), 0.0, 2.0 * kTiniest));
}

TEST(ReadingTest, Infinite)
{
    EXPECT_TRUE(identical(read_down(kInfinity, Reading::Typed), kInfinity));
    EXPECT_TRUE(identical(read_up(-kInfinity, Reading::Typed), -kInfinity));
    EXPECT_TRUE(identical(read_up(kLargest, Reading::Typed), kInfinity));
}

TEST(ReadingTest, Scaled)
{
    for (const Real factor : kEnds)
    {
        expect_same(Interval::empty(), factor);
        for (const Real lower : kEnds)
        {
            for (const Real upper : kEnds)
            {
                expect_same({lower, upper}, factor);
            }
        }
    }
}

TEST(ReadingTest, Constants)
{
    for (const Operator op : kConstants)
    {
        expect_moved(op, kPoint);
    }
}

TEST(ReadingTest, Weight)
{
    const Parameters alone{.constant = 0.0, .weights = {0.1, 0.0, 0.0}, .exponent = 1.0};
    const Interval typed = enclosed(operator_graph(Operator::Sum, alone), kUnits, Reading::Typed);
    EXPECT_TRUE(exact(typed, std::nextafter(0.1, 0.0), std::nextafter(0.1, 1.0)));
}

TEST(ReadingTest, Factor)
{
    const Interval typed =
        enclosed(operator_graph(Operator::Product, kTyped), kUnits, Reading::Typed);
    EXPECT_TRUE(exact(typed, std::nextafter(0.3, 0.0), std::nextafter(0.3, 1.0)));
}

TEST(ReadingTest, Exponent)
{
    expect_moved(Operator::ConstantPower, kHigh);
    expect_moved(Operator::SignPower, kHigh);
}

TEST(ReadingTest, Square)
{
    const Parameters square{.constant = 0.0, .weights = {}, .exponent = 2.0};
    const Graph graph = operator_graph(Operator::ConstantPower, square);
    EXPECT_TRUE(holds(enclosed(graph, {-3.0, 0.0, 0.0}, Reading::Typed), 9.0, 9.0));
}

TEST(ReadingTest, Unread)
{
    const Graph graph = operator_graph(Operator::Constant, kTyped);
    EXPECT_TRUE(exact(enclosed(graph, kPoint, Reading::Exact), 0.3, 0.3));
}

TEST(ReadingTest, Table)
{
    const std::array ramp{0.0, 1.0};
    Graph graph;
    const std::array children{graph.add_variable(0)};
    graph.add_piecewise(graph.add_piecewise_linear(ramp, ramp), children);
    const Point inside{0.5, 0.0, 0.0};
    EXPECT_TRUE(within(enclosed(graph, inside, Reading::Exact), 0.0, 1.0));
    EXPECT_TRUE(exact(enclosed(graph, inside, Reading::Typed), -kInfinity, kInfinity));
}
