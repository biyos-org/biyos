#include "expr/evaluation/gradient/gradient.hpp"

#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "curves.hpp"
#include "expr/analysis/curvature/domain.hpp"
#include "expr/analysis/intervals/enclosure.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "graphs.hpp"
#include "refusal.hpp"
#include "tolerances.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <map>
#include <numbers>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::defined_nodes;
using biyos::enclose;
using biyos::enclose_gradient;
using biyos::gradient_space;
using biyos::Graph;
using biyos::hull;
using biyos::Index;
using biyos::Interval;
using biyos::kInfinity;
using biyos::meet;
using biyos::Offset;
using biyos::Operator;
using biyos::Real;
using biyos::Seed;
using biyos::to_size;
using biyos::Tolerances;
using biyos::test::add_pwls;
using biyos::test::binary;
using biyos::test::branch;
using biyos::test::constant;
using biyos::test::Curve;
using biyos::test::curve_text;
using biyos::test::default_tolerances;
using biyos::test::exact;
using biyos::test::holds;
using biyos::test::interval_text;
using biyos::test::kUnary;
using biyos::test::kVariables;
using biyos::test::picks;
using biyos::test::piecewise;
using biyos::test::power;
using biyos::test::Random;
using biyos::test::random_graph;
using biyos::test::refusal;
using biyos::test::unary;
using biyos::test::variables;
using biyos::test::within;

using Box = std::vector<Interval>;

constexpr Interval kUnset{7.0, 8.0};
constexpr Interval kOne{1.0, 1.0};
constexpr Interval kZero{0.0, 0.0};
constexpr Interval kPositive{1.0, 2.0};
constexpr Interval kNonnegative{0.0, 1.0};
constexpr Interval kMixed{-1.0, 1.0};
constexpr Real kNoise = 0x1p-40;
constexpr Real kBelow = 1e-9;
constexpr std::array kWidths{0.0, 1e-6, 1e-2, 0.5};
constexpr int kGraphs = 150;
constexpr int kBranches = 6;
constexpr unsigned kSeed = 1953;

struct Edge
{
    Curve curve;
    Real at;
    Real inward;
};

constexpr std::array kEdges{
    Edge{{Operator::Log, 0.0}, 0.0, 1.0},
    Edge{{Operator::Sqrt, 0.0}, 0.0, 1.0},
    Edge{{Operator::Entropy, 0.0}, 0.0, 1.0},
    Edge{{Operator::ConstantPower, 0.5}, 0.0, 1.0},
    Edge{{Operator::Acosh, 0.0}, 1.0, 1.0},
    Edge{{Operator::Asin, 0.0}, -1.0, 1.0},
    Edge{{Operator::Asin, 0.0}, 1.0, -1.0},
    Edge{{Operator::Acos, 0.0}, -1.0, 1.0},
    Edge{{Operator::Acos, 0.0}, 1.0, -1.0},
    Edge{{Operator::Atanh, 0.0}, -1.0, 1.0},
    Edge{{Operator::Atanh, 0.0}, 1.0, -1.0},
};
constexpr std::array kPoles{
    Edge{{Operator::Tan, 0.0}, std::numbers::pi / 2.0, 1.0},
    Edge{{Operator::ConstantPower, -1.0}, 0.0, 1.0},
    Edge{{Operator::SignPower, 0.5}, 0.0, 1.0},
};

struct Found
{
    bool enclosed;
    std::vector<Interval> gradient;
};

std::vector<Interval> enclosures(const Graph &graph, std::span<const Interval> box)
{
    static const Tolerances tolerances = default_tolerances();
    std::vector<Interval> nodes(to_size(graph.size()), kUnset);
    enclose(graph, box, tolerances, nodes);
    return nodes;
}

Found gradient_from(const Graph &graph,
                    std::span<const Interval> nodes,
                    std::span<const Seed> seeds)
{
    std::vector<Interval> adjoints(nodes.size(), kUnset);
    std::vector<Interval> workspace(gradient_space(graph), kUnset);
    std::vector<bool> defined;
    defined_nodes(graph, nodes, defined);
    Found found{
        .enclosed = enclose_gradient(graph, nodes, defined, seeds, adjoints, workspace),
        .gradient = {},
    };
    for (Index k = 0; graph.node_of(k) >= 0; ++k)
    {
        found.gradient.push_back(adjoints[to_size(graph.node_of(k))]);
    }
    return found;
}

Found gradient_over(const Graph &graph, const Box &box, std::initializer_list<Seed> seeds)
{
    return gradient_from(graph, enclosures(graph, box), std::span(seeds.begin(), seeds.size()));
}

Found gradient_of(const Graph &graph, const Box &box, Offset root)
{
    return gradient_over(graph, box, {{.root = root, .weight = kOne}});
}

Offset add_curve(Graph &graph, const Curve &curve)
{
    const Offset x = graph.add_variable(0);
    const bool plain = std::ranges::find(kUnary, curve.op) != kUnary.end();
    return plain ? unary(graph, curve.op, x) : graph.add(curve.op, curve.exponent, std::array{x});
}

bool enclosed_near(const Edge &edge, Real from, Real to)
{
    Graph graph;
    const Offset root = add_curve(graph, edge.curve);
    const Interval first = Interval::point(edge.at + from * edge.inward);
    const Interval last = Interval::point(edge.at + to * edge.inward);
    return gradient_of(graph, {hull(first, last)}, root).enclosed;
}

testing::AssertionResult encloses(const Found &found, Index variable, Real lower, Real upper)
{
    if (!found.enclosed)
    {
        return testing::AssertionFailure() << "no verdict";
    }
    const Interval mine = found.gradient[to_size(variable)];
    const testing::AssertionResult held = holds(mine, lower, upper);
    return held ? within(mine, lower - kNoise, upper + kNoise) : held;
}

}

TEST(GradientTest, Absolute)
{
    Graph graph;
    const Offset root = unary(graph, Operator::Abs, graph.add_variable(0));
    EXPECT_TRUE(encloses(gradient_of(graph, {kZero}, root), 0, -1.0, 1.0));
    EXPECT_TRUE(encloses(gradient_of(graph, {kPositive}, root), 0, 1.0, 1.0));
}

TEST(GradientTest, Extreme)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset root = graph.add(Operator::Max, x);
    const Found tied = gradient_of(graph, {kOne, kOne}, root);
    EXPECT_TRUE(encloses(tied, 0, 0.0, 1.0));
    EXPECT_TRUE(encloses(tied, 1, 0.0, 1.0));
    const Found won = gradient_of(graph, {kOne, kZero}, root);
    EXPECT_TRUE(encloses(won, 0, 1.0, 1.0));
    EXPECT_TRUE(encloses(won, 1, 0.0, 0.0));
}

TEST(GradientTest, TouchedExtreme)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset largest = graph.add(Operator::Max, std::array{x[1], x[0]});
    const Offset root = unary(graph, Operator::Negation, largest);
    const Found found = gradient_of(graph, {kPositive, kOne}, root);
    EXPECT_TRUE(encloses(found, 0, -1.0, 0.0));
    EXPECT_TRUE(encloses(found, 1, -1.0, 0.0));
}

TEST(GradientTest, Breakpoint)
{
    Graph graph;
    add_pwls(graph);
    const Offset root = piecewise(graph, 0, graph.add_variable(0));
    EXPECT_TRUE(encloses(gradient_of(graph, {Interval::point(0.25)}, root), 0, -2.0, 1.2));
    EXPECT_TRUE(encloses(gradient_of(graph, {Interval::point(0.5)}, root), 0, 1.2, 1.2));
}

TEST(GradientTest, Edges)
{
    for (const Edge &edge : kEdges)
    {
        SCOPED_TRACE(curve_text(edge.curve) + " at " + std::to_string(edge.at));
        EXPECT_FALSE(enclosed_near(edge, 0.0, 0.0));
        EXPECT_FALSE(enclosed_near(edge, 0.0, 0.5));
        EXPECT_FALSE(enclosed_near(edge, -0.5, 0.5));
        EXPECT_FALSE(enclosed_near(edge, -0.5, -kBelow));
        EXPECT_TRUE(enclosed_near(edge, kBelow, 0.5));
    }
}

TEST(GradientTest, SmoothEdge)
{
    const Edge edge{{Operator::ConstantPower, 1.5}, 0.0, 1.0};
    EXPECT_TRUE(enclosed_near(edge, 0.0, 0.0));
    EXPECT_TRUE(enclosed_near(edge, 0.0, 0.5));
    EXPECT_FALSE(enclosed_near(edge, -0.5, 0.5));
    EXPECT_FALSE(enclosed_near(edge, -0.5, -kBelow));
}

TEST(GradientTest, Poles)
{
    for (const Edge &pole : kPoles)
    {
        SCOPED_TRACE(curve_text(pole.curve));
        EXPECT_FALSE(enclosed_near(pole, -0.5, 0.5));
        EXPECT_TRUE(enclosed_near(pole, -0.5, -kBelow));
        EXPECT_TRUE(enclosed_near(pole, kBelow, 0.5));
    }
}

TEST(GradientTest, Product)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset root = graph.add(Operator::Product, 3.0, x);
    const Found one = gradient_of(graph, {kZero, kPositive}, root);
    EXPECT_TRUE(encloses(one, 0, 3.0, 6.0));
    EXPECT_TRUE(encloses(one, 1, 0.0, 0.0));
    const Found two = gradient_of(graph, {kZero, kZero}, root);
    EXPECT_TRUE(encloses(two, 0, 0.0, 0.0));
    EXPECT_TRUE(encloses(two, 1, 0.0, 0.0));
    const Found held = gradient_of(graph, {kMixed, kPositive}, root);
    EXPECT_TRUE(encloses(held, 0, 3.0, 6.0));
    EXPECT_TRUE(encloses(held, 1, -3.0, 3.0));
}

TEST(GradientTest, Quotient)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset root = graph.add(Operator::Division, x);
    EXPECT_FALSE(gradient_of(graph, {kPositive, kNonnegative}, root).enclosed);
    EXPECT_FALSE(gradient_of(graph, {kPositive, kMixed}, root).enclosed);
    const Found found = gradient_of(graph, {kMixed, kPositive}, root);
    EXPECT_TRUE(encloses(found, 0, 0.5, 1.0));
    EXPECT_TRUE(encloses(found, 1, -1.0, 1.0));
}

TEST(GradientTest, Shared)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset twice = graph.add_sum(1.0, std::array{x}, std::array{2.0});
    const Offset square = power(graph, twice, 2.0);
    const Offset root =
        graph.add_sum(0.0, std::array{square, twice, x}, std::array{1.0, 3.0, -1.0});
    EXPECT_TRUE(encloses(gradient_of(graph, {kOne}, root), 0, 17.0, 17.0));
}

TEST(GradientTest, Leaves)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset five = constant(graph, 5.0);
    const Found leaf = gradient_of(graph, {Interval::entire(), kZero}, x[0]);
    EXPECT_TRUE(encloses(leaf, 0, 1.0, 1.0));
    EXPECT_TRUE(encloses(leaf, 1, 0.0, 0.0));
    const Found fixed = gradient_of(graph, {kZero, kZero}, five);
    EXPECT_TRUE(encloses(fixed, 0, 0.0, 0.0));
    EXPECT_TRUE(encloses(fixed, 1, 0.0, 0.0));
    EXPECT_FALSE(gradient_of(graph, {Interval::empty(), kZero}, x[0]).enclosed);
}

TEST(GradientTest, Seeds)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset square = power(graph, x[0], 2.0);
    const Offset both = graph.add_sum(0.0, x, std::array{1.0, 1.0});
    const Box box{kOne, kZero};
    const Seed first{.root = square, .weight = {2.0, 3.0}};
    const Seed second{.root = both, .weight = Interval::point(-1.0)};
    const Found found = gradient_over(graph, box, {first, second});
    EXPECT_TRUE(encloses(found, 0, 3.0, 5.0));
    EXPECT_TRUE(encloses(found, 1, -1.0, -1.0));
    EXPECT_TRUE(encloses(gradient_over(graph, box, {second, second}), 0, -2.0, -2.0));
    EXPECT_TRUE(encloses(gradient_over(graph, box, {}), 0, 0.0, 0.0));
}

TEST(GradientTest, Weights)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    for (const Interval weight : {Interval::empty(), Interval::entire(), Interval(0.0, kInfinity)})
    {
        SCOPED_TRACE(interval_text(weight));
        EXPECT_FALSE(gradient_over(graph, {kOne}, {{.root = x, .weight = weight}}).enclosed);
    }
}

TEST(GradientTest, Undefined)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset square = power(graph, x, 2.0);
    const Offset logarithm = unary(graph, Operator::Log, x);
    const Offset root = unary(graph, Operator::Sqrt, x);
    const Seed kept{.root = square, .weight = kOne};
    const Box negative{{-2.0, -1.0}};
    EXPECT_TRUE(encloses(gradient_over(graph, negative, {kept}), 0, -4.0, -2.0));
    const Seed undefined{.root = logarithm, .weight = kZero};
    EXPECT_FALSE(gradient_over(graph, negative, {kept, undefined}).enclosed);
    EXPECT_TRUE(encloses(gradient_over(graph, {kOne}, {kept, undefined}), 0, 2.0, 2.0));
    const Seed steep{.root = root, .weight = kZero};
    EXPECT_TRUE(encloses(gradient_over(graph, {kNonnegative}, {kept, steep}), 0, 0.0, 2.0));
}

TEST(GradientTest, Cancelled)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset steep = unary(graph, Operator::Sqrt, x[0]);
    const Offset root = graph.add_sum(0.0, std::array{steep, x[1]}, std::array{0.0, 2.0});
    const Found found = gradient_of(graph, {kNonnegative, kOne}, root);
    EXPECT_TRUE(encloses(found, 0, 0.0, 0.0));
    EXPECT_TRUE(encloses(found, 1, 2.0, 2.0));
    EXPECT_FALSE(gradient_of(graph, {kMixed, kOne}, root).enclosed);
}

TEST(GradientTest, Stationary)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset steep = graph.add(Operator::SignPower, 0.5, std::array{x});
    const Offset linear = graph.add(Operator::SignPower, 2.0, std::array{steep});
    const Offset product = graph.add(Operator::Product, 1.0, std::array{steep, steep});
    const Offset angle = binary(graph, Operator::Atan2, x, x);
    const Offset turned = power(graph, angle, 2.0);
    for (const Offset root : {linear, product, turned})
    {
        SCOPED_TRACE("node " + std::to_string(root));
        EXPECT_FALSE(gradient_of(graph, {kZero}, root).enclosed);
        EXPECT_TRUE(gradient_of(graph, {kOne}, root).enclosed);
    }
}

TEST(GradientTest, Flat)
{
    Graph graph;
    add_pwls(graph);
    const std::vector<Offset> x = variables(graph, 2);
    const Offset steep = unary(graph, Operator::Sqrt, x[0]);
    const Offset below = binary(graph, Operator::Less, x[1], constant(graph, 5.0));
    const Offset ahead = binary(graph, Operator::Less, steep, constant(graph, 3.0));
    const Offset lowered = graph.add_sum(-3.5, std::array{steep}, std::array{1.0});
    const Offset raised = graph.add_sum(5.0, std::array{steep}, std::array{1.0});
    const Offset largest = graph.add(Operator::Max, std::array{steep, x[1]});
    const Offset smallest = graph.add(Operator::Min, std::array{raised, x[1]});
    const Offset scaled = graph.add(Operator::Product, 1.0, std::array{ahead, x[1]});
    const Offset taken = branch(graph, below, x[1], steep);
    const Offset settled = branch(graph, ahead, x[1], x[0]);
    const Offset level =
        graph.add_sum(0.0, std::array{piecewise(graph, 1, lowered), x[1]}, std::array{1.0, 1.0});
    for (const Offset root : {largest, smallest, scaled, taken, settled, level})
    {
        SCOPED_TRACE("node " + std::to_string(root));
        const Found found = gradient_of(graph, {kNonnegative, Interval::point(2.0)}, root);
        EXPECT_TRUE(encloses(found, 0, 0.0, 0.0));
        EXPECT_TRUE(encloses(found, 1, 1.0, 1.0));
    }
}

TEST(GradientTest, Unbounded)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset square = power(graph, x, 2.0);
    const Offset wave = unary(graph, Operator::Sin, x);
    const Offset grown = graph.add_sum(0.0, std::array{x, x}, std::array{1e308, 1e308});
    EXPECT_FALSE(gradient_of(graph, {Interval::entire()}, square).enclosed);
    EXPECT_TRUE(encloses(gradient_of(graph, {Interval::entire()}, wave), 0, -1.0, 1.0));
    EXPECT_FALSE(gradient_of(graph, {kOne}, grown).enclosed);
}

TEST(GradientTest, Branches)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset above = binary(graph, Operator::Greater, x, constant(graph, 0.0));
    const Offset logarithm = unary(graph, Operator::Log, x);
    const Offset root = branch(graph, above, logarithm, unary(graph, Operator::Negation, x));
    EXPECT_TRUE(encloses(gradient_of(graph, {kPositive}, root), 0, 0.5, 1.0));
    EXPECT_TRUE(encloses(gradient_of(graph, {{-2.0, -1.0}}, root), 0, -1.0, -1.0));
    EXPECT_FALSE(gradient_of(graph, {kMixed}, root).enclosed);
}

TEST(GradientTest, Jumps)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset below = binary(graph, Operator::Less, x[0], constant(graph, 0.0));
    const Offset root = graph.add(Operator::Product, 2.0, std::array{below, x[1]});
    const Found met = gradient_of(graph, {{-2.0, -1.0}, kMixed}, root);
    EXPECT_TRUE(encloses(met, 0, 0.0, 0.0));
    EXPECT_TRUE(encloses(met, 1, 2.0, 2.0));
    EXPECT_FALSE(gradient_of(graph, {kMixed, kMixed}, root).enclosed);
    EXPECT_FALSE(gradient_of(graph, {kMixed, kMixed}, below).enclosed);
}

TEST(GradientTest, FixedExponent)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    const Offset fixed = binary(graph, Operator::Power, x[0], constant(graph, 2.0));
    const Offset free = graph.add(Operator::Power, x);
    EXPECT_TRUE(encloses(gradient_of(graph, {kMixed, kOne}, fixed), 0, -2.0, 2.0));
    EXPECT_FALSE(gradient_of(graph, {kMixed, Interval::point(2.0)}, free).enclosed);
}

TEST(GradientTest, Empty)
{
    const Graph graph;
    EXPECT_EQ(gradient_space(graph), 0U);
    EXPECT_TRUE(gradient_from(graph, {}, {}).enclosed);
}

TEST(GradientTest, Refusals)
{
    Graph graph;
    const std::vector<Offset> x = variables(graph, 2);
    graph.add(Operator::Product, 1.0, x);
    EXPECT_EQ(gradient_space(graph), 2U);
    std::vector<Interval> nodes(3, kOne);
    std::vector<Interval> adjoints(3, kOne);
    std::vector<Interval> workspace(2, kOne);
    std::vector<bool> defined(3, true);
    Seed seed{.root = 2, .weight = kOne};
    const auto sweep = [&]
    { enclose_gradient(graph, nodes, defined, std::span(&seed, 1), adjoints, workspace); };
    seed.root = 3;
    EXPECT_EQ(refusal(sweep), "invalid argument: root: 3 is not below the node count 3");
    seed.root = -1;
    EXPECT_EQ(refusal(sweep), "invalid argument: root: -1 is not below the node count 3");
    workspace.pop_back();
    EXPECT_EQ(refusal(sweep), "invalid argument: workspace: size 1, below 2");
    adjoints.pop_back();
    EXPECT_EQ(refusal(sweep), "invalid argument: adjoints: size 2, not the node count 3");
    defined.push_back(true);
    EXPECT_EQ(refusal(sweep), "invalid argument: defined: size 4, not the node count 3");
    nodes.clear();
    EXPECT_EQ(refusal(sweep), "invalid argument: nodes: size 0, not the node count 3");
}

namespace
{

struct Step
{
    std::vector<Interval> from;
    std::vector<Interval> to;
    std::vector<Interval> moves;
};

Graph mixed_graph(Random &random)
{
    Graph graph = random_graph(random);
    for (int k = 0; k < kBranches; ++k)
    {
        const std::vector<Offset> picked = picks(random, graph, 4);
        const Offset condition = binary(graph, Operator::Less, picked[0], picked[1]);
        branch(graph, condition, picked[2], picked[3]);
    }
    return graph;
}

Box random_box(Random &random)
{
    const Real width = kWidths[random.below(kWidths.size())];
    Box box;
    for (Index k = 0; k < kVariables; ++k)
    {
        const Real lower = random.uniform(-0.5, 2.0);
        box.emplace_back(lower, lower + width * random.uniform(0.0, 1.0));
    }
    return box;
}

Box point_in(const Box &box, Random &random)
{
    Box point;
    for (const Interval side : box)
    {
        const Real drawn = random.uniform(side.lower(), side.upper());
        point.push_back(Interval::point((std::min)(drawn, side.upper())));
    }
    return point;
}

Step step_in(const Graph &graph, const Box &box, Random &random)
{
    const Box from = point_in(box, random);
    const Box to = point_in(box, random);
    Step step{.from = enclosures(graph, from), .to = enclosures(graph, to), .moves = {}};
    for (std::size_t k = 0; k < box.size(); ++k)
    {
        step.moves.push_back(to[k] - from[k]);
    }
    return step;
}

void expect_change(const Step &step, const Found &found, Offset root)
{
    Interval bound = kZero;
    for (std::size_t k = 0; k < step.moves.size(); ++k)
    {
        bound = bound + found.gradient[k] * step.moves[k];
    }
    const Interval change = step.to[to_size(root)] - step.from[to_size(root)];
    EXPECT_FALSE(meet(change, bound).is_empty())
        << "node " << root << " changes by " << interval_text(change) << ", outside "
        << interval_text(bound);
}

}

TEST(GradientTest, MeanValue)
{
    Random random(kSeed);
    std::map<Operator, int> enclosed;
    for (int k = 0; k < kGraphs; ++k)
    {
        const Graph graph = mixed_graph(random);
        const Box box = random_box(random);
        const std::vector<Interval> nodes = enclosures(graph, box);
        const std::array steps{step_in(graph, box, random), step_in(graph, box, random)};
        for (Offset root = 0; root < graph.size(); ++root)
        {
            SCOPED_TRACE("graph " + std::to_string(k));
            const Seed seed{.root = root, .weight = kOne};
            const Found found = gradient_from(graph, nodes, std::span(&seed, 1));
            enclosed[graph.op(root)] += found.enclosed ? 1 : 0;
            for (const Step &step : steps)
            {
                if (found.enclosed)
                {
                    expect_change(step, found, root);
                }
            }
        }
    }
    for (const auto &[op, seen] : enclosed)
    {
        EXPECT_GT(seen, 0) << curve_text({op, 1.0});
    }
}
