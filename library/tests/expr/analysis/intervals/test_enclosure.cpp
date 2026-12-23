#include "biyos/biyos.h"
#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/enclosure.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "expr/graph/builder.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "reference.hpp"
#include "refusal.hpp"
#include "sampling.hpp"
#include "sweep.hpp"
#include "tolerances.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Builder;
using biyos::enclose;
using biyos::Graph;
using biyos::Interval;
using biyos::Offset;
using biyos::Operator;
using biyos::Real;
using biyos::shifted;
using biyos::Tolerances;
using biyos::test::Box;
using biyos::test::box_of;
using biyos::test::Check;
using biyos::test::default_tolerances;
using biyos::test::enclosures;
using biyos::test::Engine;
using biyos::test::evaluate;
using biyos::test::exact;
using biyos::test::expect_sampled;
using biyos::test::holds;
using biyos::test::operator_graph;
using biyos::test::Parameters;
using biyos::test::parameters_of;
using biyos::test::Point;
using biyos::test::refusal;
using biyos::test::sampled_codes;
using biyos::test::text;
using biyos::test::within;

constexpr std::uint64_t kSeed = 20261111;
constexpr int kBoxes = 300;
constexpr int kExact = 0;
constexpr int kLevels = 64;
constexpr int kLevelSteps = 4;
constexpr Real kInfinity = std::numeric_limits<Real>::infinity();

constexpr Parameters kFixed{
    .constant = 2.5,
    .weights = {0.1, 0.2, 0.3},
    .exponent = 1.5,
};

struct Connected
{
    Box box;
    std::array<Interval, 3> wanted;
};

constexpr Interval kTrue{1.0, 1.0};
constexpr Interval kFalse{0.0, 0.0};
constexpr Interval kUnknown{0.0, 1.0};

const std::array kConnected{
    Connected{.box = {Interval(1.0, 2.0), Interval(3.0, 4.0), Interval(1.0, 2.0)},
              .wanted = {kTrue, kTrue, kFalse}},
    Connected{.box = {Interval(1.0, 2.0), Interval(3.0, 4.0), Interval(2.0, 5.0)},
              .wanted = {kUnknown, kTrue, kFalse}},
    Connected{.box = {Interval(3.0, 4.0), Interval(1.0, 2.0), Interval(0.0, 0.5)},
              .wanted = {kFalse, kTrue, kTrue}},
    Connected{.box = {Interval(3.0, 4.0), Interval(1.0, 2.0), Interval(1.5, 3.0)},
              .wanted = {kFalse, kUnknown, kTrue}},
    Connected{.box = {Interval(1.0, 3.0), Interval(2.0, 4.0), Interval(2.0, 4.0)},
              .wanted = {kUnknown, kUnknown, kUnknown}},
};

Offset rational(Graph &graph)
{
    Builder build(graph);
    const std::array one{1.0};
    build.variable(0);
    build.apply(Operator::Sin, 1);
    build.variable(1);
    build.product(1.0, 2);
    build.apply(Operator::Exp, 1);
    build.variable(0);
    build.power(2.0);
    build.sum(1.0, one);
    build.apply(Operator::Division, 2);
    return build.finish();
}

Offset distance(Graph &graph)
{
    Builder build(graph);
    const std::array difference{1.0, -1.0};
    const std::array one{1.0};
    const std::array both{1.0, 1.0};
    build.variable(0);
    build.variable(1);
    build.sum(0.0, difference);
    build.apply(Operator::Abs, 1);
    build.sum(1.0, one);
    build.apply(Operator::Log, 1);
    build.variable(0);
    build.variable(1);
    build.constant(0.0);
    build.apply(Operator::Max, 3);
    build.apply(Operator::Sqrt, 1);
    build.sum(0.0, both);
    return build.finish();
}

Offset smooth(Graph &graph)
{
    Builder build(graph);
    const std::array weights{1.0, -1.0, 1.0};
    build.variable(0);
    build.power(2.0);
    build.apply(Operator::Entropy, 1);
    build.variable(0);
    build.variable(1);
    build.product(1.0, 2);
    build.apply(Operator::Tanh, 1);
    build.variable(2);
    build.apply(Operator::Erf, 1);
    build.variable(0);
    build.apply(Operator::Cosh, 1);
    build.apply(Operator::Division, 2);
    build.sum(0.0, weights);
    return build.finish();
}

Offset tower(Graph &graph)
{
    Builder build(graph);
    const std::array one{1.0};
    build.variable(0);
    build.apply(Operator::Abs, 1);
    build.sum(1.0, one);
    build.variable(1);
    build.apply(Operator::Sin, 1);
    build.apply(Operator::Power, 2);
    build.variable(0);
    build.variable(1);
    build.apply(Operator::Division, 2);
    build.apply(Operator::Atan, 1);
    build.product(1.0, 2);
    return build.finish();
}

Offset inverse(Graph &graph)
{
    Builder build(graph);
    const std::array difference{1.0, -1.0};
    const std::array one{1.0};
    const std::array weights{1.0, -1.0, 1.0, 1.0};
    build.variable(0);
    build.variable(1);
    build.sum(0.0, difference);
    build.sign_power(1.5);
    build.variable(2);
    build.apply(Operator::Asinh, 1);
    build.variable(0);
    build.power(2.0);
    build.sum(1.0, one);
    build.apply(Operator::Acosh, 1);
    build.variable(1);
    build.apply(Operator::Tanh, 1);
    build.apply(Operator::Atanh, 1);
    build.sum(0.0, weights);
    return build.finish();
}

Offset circle(Graph &graph)
{
    Builder build(graph);
    const std::array tenth{0.1};
    const std::array weights{1.0, 1.0, 1.0, 1.0};
    build.variable(0);
    build.apply(Operator::Sin, 1);
    build.apply(Operator::Asin, 1);
    build.variable(1);
    build.apply(Operator::Cos, 1);
    build.apply(Operator::Acos, 1);
    build.variable(0);
    build.sum(0.0, tenth);
    build.apply(Operator::Tan, 1);
    build.variable(0);
    build.variable(1);
    build.variable(2);
    build.apply(Operator::Min, 3);
    build.sum(0.0, weights);
    return build.finish();
}

Offset shared(Graph &graph)
{
    Builder inner(graph);
    const std::array both{1.0, 1.0};
    const std::array one{1.0};
    const std::array weights{1.0, 1.0, -1.0};
    inner.variable(0);
    inner.apply(Operator::Sin, 1);
    inner.variable(1);
    inner.sum(0.0, both);
    const Offset common = inner.finish();
    Builder build(graph);
    build.node(common);
    build.node(common);
    build.product(1.0, 2);
    build.node(common);
    build.apply(Operator::Exp, 1);
    build.node(common);
    build.node(common);
    build.power(2.0);
    build.sum(1.0, one);
    build.apply(Operator::Division, 2);
    build.sum(0.0, weights);
    return build.finish();
}

using Composite = Offset (*)(Graph &);

constexpr std::array<Composite, 7> kComposites{
    rational,
    distance,
    smooth,
    tower,
    inverse,
    circle,
    shared,
};

void expect_margin(Operator op, const Point &point, int steps)
{
    const Graph graph = operator_graph(op, kFixed);
    const std::array box{Interval::point(point[0]),
                         Interval::point(point[1]),
                         Interval::point(point[2])};
    const std::vector<Interval> nodes = enclosures(graph, box);
    std::vector<Real> values(nodes.size());
    evaluate(graph, point, values);
    const Interval found = nodes.back();
    const Real value = values.back();
    SCOPED_TRACE("operator " + std::to_string(static_cast<int>(op)) + " at " + text(point[0]));
    EXPECT_LE(found.lower(), shifted(value, -steps));
    EXPECT_GE(found.upper(), shifted(value, steps));
    if (steps == kExact)
    {
        EXPECT_GE(found.lower(), value);
        EXPECT_LE(found.upper(), value);
    }
}

}

TEST(IntervalTest, Sampled)
{
    for (const int number : sampled_codes())
    {
        const auto op = static_cast<Operator>(number);
        SCOPED_TRACE("operator " + std::to_string(number));
        Engine engine(kSeed + static_cast<std::uint64_t>(number));
        int reported = 0;
        for (int round = 0; round < kBoxes; ++round)
        {
            const Graph graph = operator_graph(op, parameters_of(op, engine));
            const Box box = box_of(engine);
            const std::vector<Interval> nodes = enclosures(graph, box);
            const Check check{.graph = graph, .box = box, .nodes = nodes, .reported = reported};
            expect_sampled(check, engine);
        }
    }
}

TEST(IntervalTest, Composed)
{
    Engine engine(kSeed);
    int reported = 0;
    for (std::size_t k = 0; k < kComposites.size(); ++k)
    {
        SCOPED_TRACE("composite " + std::to_string(k));
        for (int round = 0; round < kBoxes; ++round)
        {
            Graph graph;
            kComposites[k](graph);
            const Box box = box_of(engine);
            const std::vector<Interval> nodes = enclosures(graph, box);
            const Check check{.graph = graph, .box = box, .nodes = nodes, .reported = reported};
            expect_sampled(check, engine);
        }
    }
}

TEST(IntervalTest, EmptyBox)
{
    const std::array box{Interval::empty(), Interval::empty(), Interval::empty()};
    for (const int number : sampled_codes())
    {
        const auto op = static_cast<Operator>(number);
        const Graph graph = operator_graph(op, kFixed);
        const std::vector<Interval> nodes = enclosures(graph, box);
        for (Offset node = 0; node < graph.size(); ++node)
        {
            const bool constant = graph.op(node) == Operator::Constant;
            EXPECT_EQ(nodes[static_cast<std::size_t>(node)].is_empty(), !constant) << number;
        }
    }
}

TEST(IntervalTest, EmptyChild)
{
    Graph graph;
    const std::array children{graph.add_variable(0), graph.add_variable(1)};
    const Offset angle = graph.add(Operator::Atan2, children);
    const Interval held(1.0, 2.0);
    for (const Box &box : {Box{Interval::empty(), held, held}, Box{held, Interval::empty(), held}})
    {
        EXPECT_TRUE(enclosures(graph, box)[static_cast<std::size_t>(angle)].is_empty());
    }
}

TEST(IntervalTest, Connectives)
{
    const Interval held(1.0, 2.0);
    for (int code = BIYOS_OP_AND; code <= BIYOS_OP_NOT; ++code)
    {
        const auto op = static_cast<Operator>(code);
        Graph graph;
        const std::array x{graph.add_variable(0), graph.add_variable(1), graph.add_variable(2)};
        const std::array conditions{graph.add(Operator::Less, std::span(x).first(2)),
                                    graph.add(Operator::Greater, std::span(x).last(2))};
        const std::span<const Offset> children =
            op == Operator::Not ? std::span(conditions).first(1) : std::span(conditions);
        const auto node = static_cast<std::size_t>(graph.add(op, children));
        const std::size_t row = static_cast<std::size_t>(code - BIYOS_OP_AND);
        for (std::size_t k = 0; k < kConnected.size(); ++k)
        {
            const Interval found = enclosures(graph, kConnected[k].box)[node];
            const Interval wanted = kConnected[k].wanted[row];
            EXPECT_TRUE(exact(found, wanted.lower(), wanted.upper())) << code << " box " << k;
        }
        const Box first{Interval::empty(), held, held};
        EXPECT_TRUE(enclosures(graph, first)[node].is_empty()) << code;
        const Box last{held, held, Interval::empty()};
        EXPECT_EQ(enclosures(graph, last)[node].is_empty(), op != Operator::Not) << code;
    }
}

TEST(IntervalTest, Branches)
{
    Graph graph;
    const std::array x{graph.add_variable(0), graph.add_variable(1), graph.add_variable(2)};
    const Offset below = graph.add(Operator::Less, std::span(x).first(2));
    const auto node =
        static_cast<std::size_t>(graph.add(Operator::If, std::array{below, x[1], x[2]}));
    const Interval held(1.0, 2.0);
    const Interval high(3.0, 4.0);
    const Interval low(-1.0, 0.0);
    EXPECT_TRUE(exact(enclosures(graph, Box{held, high, low})[node], 3.0, 4.0));
    EXPECT_TRUE(exact(enclosures(graph, Box{high, held, low})[node], -1.0, 0.0));
    EXPECT_TRUE(exact(enclosures(graph, Box{Interval(1.0, 4.0), high, low})[node], -1.0, 4.0));
    EXPECT_TRUE(enclosures(graph, Box{Interval::empty(), high, held})[node].is_empty());
    EXPECT_TRUE(exact(enclosures(graph, Box{held, high, Interval::empty()})[node], 3.0, 4.0));
    const Offset zero = graph.add(Operator::Constant, 0.0, {});
    const Offset positive = graph.add(Operator::GreaterEqual, std::array{x[0], zero});
    const Offset root = graph.add(Operator::Sqrt, std::span(x).first(1));
    const auto domain =
        static_cast<std::size_t>(graph.add(Operator::If, std::array{positive, root, zero}));
    EXPECT_TRUE(exact(enclosures(graph, Box{Interval(-2.0, -1.0), held, held})[domain], 0.0, 0.0));
}

TEST(IntervalTest, Comparisons)
{
    const Interval held(1.0, 2.0);
    const std::array decided{1.0, 0.0, 0.0, 1.0, 0.0, 1.0};
    for (int code = BIYOS_OP_LE; code <= BIYOS_OP_NE; ++code)
    {
        Graph graph;
        const std::array children{graph.add_variable(0), graph.add_variable(1)};
        const auto node =
            static_cast<std::size_t>(graph.add(static_cast<Operator>(code), children));
        const Real truth = decided[static_cast<std::size_t>(code - BIYOS_OP_LE)];
        const Box apart{held, Interval(3.0, 4.0), held};
        EXPECT_TRUE(exact(enclosures(graph, apart)[node], truth, truth)) << code;
        const Box overlap{held, Interval(1.5, 3.0), held};
        EXPECT_TRUE(exact(enclosures(graph, overlap)[node], 0.0, 1.0)) << code;
        const Box first{Interval::empty(), held, held};
        EXPECT_TRUE(enclosures(graph, first)[node].is_empty()) << code;
        const Box second{held, Interval::empty(), held};
        EXPECT_TRUE(enclosures(graph, second)[node].is_empty()) << code;
    }
}

TEST(IntervalTest, Margin)
{
    using biyos::kLibmSteps;
    using biyos::kRoundedSteps;
    expect_margin(Operator::Constant, {0.0}, kExact);
    expect_margin(Operator::Variable, {1.25, 2.5, 3.75}, kExact);
    expect_margin(Operator::Sum, {1.0, 1.0, 1.0}, kRoundedSteps);
    expect_margin(Operator::Product, {0.1, 0.7, 1.3}, kRoundedSteps);
    expect_margin(Operator::Negation, {1.5}, kExact);
    expect_margin(Operator::Division, {1.0, 3.0}, kRoundedSteps);
    expect_margin(Operator::ConstantPower, {2.0}, kLibmSteps);
    expect_margin(Operator::Power, {2.0, 0.5}, kLibmSteps);
    expect_margin(Operator::Exp, {1.0}, kLibmSteps);
    expect_margin(Operator::Log, {2.0}, kLibmSteps);
    expect_margin(Operator::Sqrt, {2.0}, kRoundedSteps);
    expect_margin(Operator::Sin, {1.0}, kLibmSteps);
    expect_margin(Operator::Cos, {1.0}, kLibmSteps);
    expect_margin(Operator::Tan, {1.0}, kLibmSteps);
    expect_margin(Operator::Abs, {-2.0}, kExact);
    expect_margin(Operator::Max, {1.0, 3.0, 2.0}, kExact);
    expect_margin(Operator::Min, {2.0, 1.0, 3.0}, kExact);
    expect_margin(Operator::Asin, {0.5}, kLibmSteps);
    expect_margin(Operator::Acos, {0.5}, kLibmSteps);
    expect_margin(Operator::Atan, {2.0}, kLibmSteps);
    expect_margin(Operator::Sinh, {1.0}, kLibmSteps);
    expect_margin(Operator::Cosh, {1.0}, kLibmSteps);
    expect_margin(Operator::Tanh, {0.5}, kLibmSteps);
    expect_margin(Operator::Asinh, {1.0}, kLibmSteps);
    expect_margin(Operator::Acosh, {2.0}, kLibmSteps);
    expect_margin(Operator::Atanh, {0.5}, kLibmSteps);
    expect_margin(Operator::Entropy, {2.0}, kLibmSteps);
    expect_margin(Operator::SignPower, {-2.0}, kLibmSteps);
    expect_margin(Operator::Erf, {0.3}, kLibmSteps);
}

TEST(IntervalTest, Propagated)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset root = graph.add(Operator::Log, std::span(&x, 1));
    const Offset grown = graph.add(Operator::Exp, std::span(&root, 1));
    const std::array terms{grown, x};
    const std::array weights{1.0, 1.0};
    graph.add_sum(0.0, terms, weights);
    const std::array box{Interval(-2.0, -1.0)};
    const std::vector<Interval> nodes = enclosures(graph, box);
    EXPECT_FALSE(nodes[0].is_empty());
    EXPECT_TRUE(nodes[1].is_empty());
    EXPECT_TRUE(nodes[2].is_empty());
    EXPECT_TRUE(nodes[3].is_empty());
}

TEST(IntervalTest, ZeroWeights)
{
    Graph graph;
    const std::array x{graph.add_variable(0), graph.add_variable(1)};
    const std::array weights{1.0, 0.0};
    const Offset sum = graph.add_sum(3.0, x, weights);
    const Offset product = graph.add(Operator::Product, 2.0, x);
    const Offset scaled = graph.add(Operator::Product, 0.0, std::span(&x[1], 1));
    const std::array box{Interval(0.0, 0.0), Interval::entire()};
    std::vector<Interval> nodes = enclosures(graph, box);
    EXPECT_TRUE(exact(nodes[static_cast<std::size_t>(sum)], 3.0, 3.0));
    EXPECT_TRUE(exact(nodes[static_cast<std::size_t>(product)], 0.0, 0.0));
    EXPECT_TRUE(exact(nodes[static_cast<std::size_t>(scaled)], 0.0, 0.0));
    const std::array half{Interval(-kInfinity, 0.0), Interval(1.0, 2.0)};
    nodes = enclosures(graph, half);
    EXPECT_TRUE(exact(nodes[static_cast<std::size_t>(sum)], -kInfinity, 3.0));
}

TEST(IntervalTest, Shared)
{
    Graph graph;
    Offset node = graph.add_variable(0);
    const std::array weights{1.0, 1.0};
    for (int level = 0; level < kLevels; ++level)
    {
        const std::array terms{node, node};
        node = graph.add_sum(0.0, terms, weights);
    }
    ASSERT_EQ(graph.size(), kLevels + 1);
    const std::array box{Interval(1.0, 2.0)};
    const std::vector<Interval> nodes = enclosures(graph, box);
    for (int level = 0; level <= kLevels; ++level)
    {
        const Real low = std::ldexp(1.0, level);
        const Real high = 2 * low;
        const Interval found = nodes[static_cast<std::size_t>(level)];
        const int steps = kLevelSteps * level;
        EXPECT_TRUE(holds(found, low, high)) << level;
        EXPECT_TRUE(within(found, shifted(low, -steps), shifted(high, steps))) << level;
    }
}

TEST(IntervalTest, Sizes)
{
    Graph graph;
    const Offset x = graph.add_variable(3);
    graph.add(Operator::Exp, std::span(&x, 1));
    const std::vector<Interval> box(4, Interval(0.0, 1.0));
    std::vector<Interval> small(1, Interval::empty());
    const Tolerances tolerances = default_tolerances();
    EXPECT_EQ(refusal([&] { enclose(graph, box, tolerances, small); }),
              "invalid argument: nodes: size 1, not the node count 2");
    std::vector<Interval> nodes(2, Interval::empty());
    const std::array short_box{Interval(0.0, 1.0)};
    EXPECT_EQ(refusal([&] { enclose(graph, short_box, tolerances, nodes); }),
              "invalid argument: box: size 1 does not cover variable 3");
    EXPECT_TRUE(nodes[0].is_empty());
    EXPECT_TRUE(nodes[1].is_empty());
    enclose(graph, box, tolerances, nodes);
    EXPECT_TRUE(holds(nodes[1], 1.0, std::exp(1.0)));
}
