#include "expr/analysis/narrowing/narrowing.hpp"

#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "narrowed.hpp"
#include "reference.hpp"
#include "refusal.hpp"
#include "sampling.hpp"
#include "tolerances.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Graph;
using biyos::hull;
using biyos::Interval;
using biyos::kInfinity;
using biyos::meet;
using biyos::narrow_children;
using biyos::narrowing_space;
using biyos::Offset;
using biyos::Operator;
using biyos::Real;
using biyos::shifted;
using biyos::to_size;
using biyos::Tolerances;
using biyos::test::Box;
using biyos::test::box_of;
using biyos::test::default_tolerances;
using biyos::test::enclosures;
using biyos::test::Engine;
using biyos::test::evaluate;
using biyos::test::fits;
using biyos::test::holds;
using biyos::test::interval_text;
using biyos::test::kDimension;
using biyos::test::name_of;
using biyos::test::narrowed;
using biyos::test::operator_graph;
using biyos::test::Parameters;
using biyos::test::parameters_of;
using biyos::test::Point;
using biyos::test::refusal;
using biyos::test::sampled_codes;
using biyos::test::samples_of;
using biyos::test::within;

constexpr std::uint64_t kSeed = 20261222;
constexpr int kBoxes = 60;
constexpr int kDraws = 400;
constexpr int kEdge = 4;
constexpr std::size_t kStride = 5;
constexpr Real kQuarter = 0.25;
constexpr Real kShare = 1e-6;
constexpr Real kFar = 1e7;

constexpr Parameters kFixed{
    .constant = 2.5,
    .weights = {0.5, -1.0, 2.0},
    .exponent = 3.0,
};

struct Scene
{
    const Graph &graph;
    const Tolerances &tolerances;
    std::span<const Interval> nodes;
};

Operator last_operator(const Graph &graph)
{
    return graph.op(graph.size() - 1);
}

std::span<const Offset> last_children(const Graph &graph)
{
    return graph.children(graph.size() - 1);
}

std::vector<Interval> values_at(const Scene &scene, const Point &point)
{
    Box box{Interval::empty(), Interval::empty(), Interval::empty()};
    std::ranges::transform(point, box.begin(), &Interval::point);
    return enclosures(scene.graph, box, scene.tolerances);
}

bool defined(const Graph &graph, const Point &point)
{
    std::vector<Real> values(to_size(graph.size()));
    evaluate(graph, point, values);
    return !std::isnan(values.back());
}

std::vector<Interval> copy_of(const Scene &scene)
{
    return {scene.nodes.begin(), scene.nodes.end()};
}

void expect_kept(const Scene &scene, Interval image, std::span<const Interval> values)
{
    std::vector<Interval> nodes = copy_of(scene);
    nodes.back() = image;
    const std::vector<Interval> found = narrowed(scene.graph, nodes, scene.tolerances);
    for (const Offset child : last_children(scene.graph))
    {
        const std::size_t k = to_size(child);
        const Interval before = scene.nodes[k];
        EXPECT_TRUE(holds(found[k], values[k].lower(), values[k].upper()))
            << name_of(last_operator(scene.graph)) << " in " << interval_text(image) << " cut "
            << interval_text(before);
        EXPECT_TRUE(within(found[k], before.lower(), before.upper()))
            << name_of(last_operator(scene.graph));
    }
}

void expect_samples_kept(const Scene &scene, std::span<const Point> samples)
{
    std::vector<Interval> previous;
    for (std::size_t k = 0; k < samples.size(); k += kStride)
    {
        const std::vector<Interval> values = values_at(scene, samples[k]);
        if (values.back().is_empty() || !defined(scene.graph, samples[k]))
        {
            continue;
        }
        expect_kept(scene, values.back(), values);
        if (!previous.empty())
        {
            const Interval both = hull(values.back(), previous.back());
            expect_kept(scene, both, values);
            expect_kept(scene, both, previous);
        }
        previous = values;
    }
}

Real quarters(Engine &engine, std::uint64_t reach)
{
    const auto steps = static_cast<Real>(engine() % (2 * reach + 1));
    return kQuarter * (steps - static_cast<Real>(reach));
}

Real quarters_or_infinite(Engine &engine, Real infinite)
{
    return engine() % 8 == 0 ? infinite : quarters(engine, 32);
}

Interval simple_interval(Engine &engine)
{
    const Real first = quarters_or_infinite(engine, -kInfinity);
    const Real last = quarters_or_infinite(engine, kInfinity);
    return {(std::min)(first, last), (std::max)(first, last)};
}

Interval simple_image(Engine &engine)
{
    const std::uint64_t reach = engine() % 2 == 0 ? 6 : 32;
    const Real first = quarters(engine, reach);
    const Real last = quarters(engine, reach);
    return {(std::min)(first, last), (std::max)(first, last)};
}

Parameters simple_parameters(Operator op, Engine &engine)
{
    Parameters parameters = parameters_of(op, engine);
    parameters.constant = quarters(engine, 8);
    for (Real &weight : parameters.weights)
    {
        weight = quarters(engine, 8);
    }
    return parameters;
}

Interval first_part(Interval child)
{
    const Real lower = child.lower();
    const Real end = std::isinf(lower) ? -kFar : lower + kShare * (1.0 + std::fabs(lower));
    return meet(child, {lower, end});
}

std::string nodes_text(std::span<const Interval> nodes)
{
    std::string text;
    for (const Interval node : nodes)
    {
        text += " " + interval_text(node);
    }
    return text;
}

bool reaches(const Scene &scene, std::size_t variable, Interval part)
{
    Box box{scene.nodes[0], scene.nodes[1], scene.nodes[2]};
    box[variable] = part;
    const std::vector<Interval> values = enclosures(scene.graph, box, scene.tolerances);
    return !meet(values.back(), scene.nodes.back()).is_empty();
}

void expect_tight(const Scene &scene)
{
    const std::vector<Interval> found = narrowed(scene.graph, copy_of(scene), scene.tolerances);
    for (const Offset child : last_children(scene.graph))
    {
        const std::size_t k = to_size(child);
        const bool tight = found[k].is_empty() || (reaches(scene, k, first_part(found[k])) &&
                                                   reaches(scene, k, -first_part(-found[k])));
        EXPECT_TRUE(tight) << name_of(last_operator(scene.graph)) << " child " << k << ":"
                           << nodes_text(scene.nodes) << " gave" << nodes_text(found);
    }
}

bool over_variables(const Graph &graph)
{
    const auto is_variable = [&graph](Offset child)
    { return graph.op(child) == Operator::Variable; };
    return std::ranges::all_of(last_children(graph), is_variable);
}

std::vector<Interval> simple_nodes(const Graph &graph, Engine &engine)
{
    std::vector<Interval> nodes(to_size(graph.size()), simple_image(engine));
    for (std::size_t variable = 0; variable < kDimension; ++variable)
    {
        nodes[variable] = simple_interval(engine);
    }
    if (last_operator(graph) == Operator::Power)
    {
        nodes[0] = abs(nodes[0]);
    }
    return nodes;
}

Interval thin_interval(Engine &engine)
{
    const auto width = static_cast<int>(engine() % 3);
    const Real lower = quarters(engine, 16);
    return {lower, shifted(lower, width)};
}

std::vector<Interval> edge_nodes(const Graph &graph, const Tolerances &tolerances, Engine &engine)
{
    const Box box{thin_interval(engine), thin_interval(engine), thin_interval(engine)};
    std::vector<Interval> nodes = enclosures(graph, box, tolerances);
    const Interval image = nodes.back();
    const Real end = engine() % 2 == 0 ? image.lower() : image.upper();
    const auto steps = static_cast<int>(engine() % (2 * kEdge + 1)) - kEdge;
    nodes.back() = Interval::point(shifted(end, steps));
    return nodes;
}

std::size_t empties(const std::vector<Interval> &nodes, std::span<const Offset> children)
{
    std::size_t total = 0;
    for (const Offset child : children)
    {
        if (nodes[to_size(child)].is_empty())
        {
            ++total;
        }
    }
    return total;
}

std::vector<Interval> wide_nodes(const Graph &graph)
{
    return std::vector<Interval>(to_size(graph.size()), Interval(-4.0, 4.0));
}

}

TEST(NarrowingTest, Sampled)
{
    Engine engine(kSeed);
    const Tolerances tolerances = default_tolerances();
    for (const int code : sampled_codes())
    {
        const auto op = static_cast<Operator>(code);
        for (int k = 0; k < kBoxes; ++k)
        {
            const Graph graph = operator_graph(op, parameters_of(op, engine));
            const Box box = box_of(engine);
            const std::vector<Interval> nodes = enclosures(graph, box, tolerances);
            const Scene scene{.graph = graph, .tolerances = tolerances, .nodes = nodes};
            expect_samples_kept(scene, samples_of(box, engine));
        }
    }
}

TEST(NarrowingTest, Tight)
{
    Engine engine(kSeed);
    const Tolerances tolerances = default_tolerances();
    for (const int code : sampled_codes())
    {
        const auto op = static_cast<Operator>(code);
        for (int k = 0; k < kDraws; ++k)
        {
            const Graph graph = operator_graph(op, simple_parameters(op, engine));
            if (!over_variables(graph))
            {
                break;
            }
            const std::vector<Interval> nodes = simple_nodes(graph, engine);
            expect_tight({.graph = graph, .tolerances = tolerances, .nodes = nodes});
        }
    }
}

TEST(NarrowingTest, EmptyNode)
{
    const Tolerances tolerances = default_tolerances();
    for (const int code : sampled_codes())
    {
        const Graph graph = operator_graph(static_cast<Operator>(code), kFixed);
        std::vector<Interval> nodes = wide_nodes(graph);
        nodes.back() = Interval::empty();
        const std::vector<Interval> found = narrowed(graph, nodes, tolerances);
        for (const Offset child : last_children(graph))
        {
            EXPECT_TRUE(found[to_size(child)].is_empty()) << name_of(last_operator(graph));
        }
    }
}

TEST(NarrowingTest, EmptyChild)
{
    const Tolerances tolerances = default_tolerances();
    for (const int code : sampled_codes())
    {
        const Graph graph = operator_graph(static_cast<Operator>(code), kFixed);
        if (last_operator(graph) == Operator::If)
        {
            continue;
        }
        for (const Offset emptied : last_children(graph))
        {
            std::vector<Interval> nodes = wide_nodes(graph);
            nodes[to_size(emptied)] = Interval::empty();
            const std::vector<Interval> found = narrowed(graph, nodes, tolerances);
            for (const Offset child : last_children(graph))
            {
                EXPECT_TRUE(found[to_size(child)].is_empty()) << name_of(last_operator(graph));
            }
        }
    }
}

TEST(NarrowingTest, EmptyTogether)
{
    Engine engine(kSeed);
    const Tolerances tolerances = default_tolerances();
    for (const int code : sampled_codes())
    {
        const auto op = static_cast<Operator>(code);
        for (int k = 0; k < kDraws && op != Operator::If; ++k)
        {
            const Graph graph = operator_graph(op, simple_parameters(op, engine));
            const std::vector<Interval> nodes = edge_nodes(graph, tolerances, engine);
            const std::vector<Interval> found = narrowed(graph, nodes, tolerances);
            const std::span<const Offset> children = last_children(graph);
            const std::size_t empty = empties(found, children);
            EXPECT_TRUE(empty == 0 || empty == children.size())
                << name_of(op) << ":" << nodes_text(nodes) << " gave" << nodes_text(found);
        }
    }
}

TEST(NarrowingTest, Leaves)
{
    const Tolerances tolerances = default_tolerances();
    Graph graph;
    graph.add_variable(0);
    std::vector<Interval> nodes{Interval(-1.0, 1.0)};
    EXPECT_TRUE(fits(narrowed(graph, nodes, tolerances)[0], -1.0, 1.0));
    graph.add(Operator::Constant, 2.0, {});
    nodes.emplace_back(5.0, 6.0);
    const std::vector<Interval> found = narrowed(graph, nodes, tolerances);
    EXPECT_TRUE(fits(found[0], -1.0, 1.0));
    EXPECT_TRUE(fits(found[1], 5.0, 6.0));
}

TEST(NarrowingTest, RepeatedChild)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    graph.add(Operator::Product, 1.0, std::array{x, x});
    const std::vector<Interval> nodes{Interval(1.0, 8.0), Interval(16.0, 16.0)};
    const std::vector<Interval> found = narrowed(graph, nodes, default_tolerances());
    EXPECT_TRUE(fits(found[0], 2.0, 8.0));
}

TEST(NarrowingTest, OneNode)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset inner = graph.add(Operator::Exp, std::array{x});
    graph.add(Operator::Negation, std::array{inner});
    const std::vector<Interval> nodes{Interval(-9.0, 9.0), Interval(0.0, 5.0), Interval(-1.0, 9.0)};
    const std::vector<Interval> found = narrowed(graph, nodes, default_tolerances());
    EXPECT_TRUE(fits(found[0], -9.0, 9.0));
    EXPECT_TRUE(fits(found[1], 0.0, 1.0));
    EXPECT_TRUE(fits(found[2], -1.0, 9.0));
}

TEST(NarrowingTest, Sizes)
{
    const Graph graph = operator_graph(Operator::Max, kFixed);
    const Tolerances tolerances = default_tolerances();
    std::vector<Interval> nodes = wide_nodes(graph);
    std::vector<Interval> workspace(narrowing_space(graph), Interval::empty());
    const Offset last = graph.size() - 1;
    EXPECT_EQ(narrowing_space(Graph()), 0U);
    EXPECT_EQ(workspace.size(), 2 * kDimension);
    EXPECT_EQ(refusal([&] { narrow_children(graph, last, tolerances, {}, workspace); }),
              "invalid argument: nodes: size 0, not the node count 4");
    EXPECT_EQ(refusal([&] { narrow_children(graph, last + 1, tolerances, nodes, workspace); }),
              "invalid argument: node: 4 is not below the node count 4");
    EXPECT_EQ(refusal([&] { narrow_children(graph, -1, tolerances, nodes, workspace); }),
              "invalid argument: node: -1 is not below the node count 4");
    EXPECT_EQ(refusal([&] { narrow_children(graph, last, tolerances, nodes, {}); }),
              "invalid argument: workspace: size 0, below 6");
}
