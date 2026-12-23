#include "narrowed.hpp"

#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "expr/analysis/narrowing/narrowing.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "sampling.hpp"
#include "tolerances.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

using biyos::Graph;
using biyos::Interval;
using biyos::Offset;
using biyos::Operator;
using biyos::Real;
using biyos::Tolerances;

namespace
{

constexpr Real kSlack = 1e-9;
constexpr Real kReach = 3.0;

biyos::test::Parameters plain(Real exponent)
{
    return {.constant = 1.0, .weights = {1.0, 1.0, 1.0}, .exponent = exponent};
}

std::array<Interval, 4> children_at(Real x)
{
    return {
        Interval::point(x),
        Interval(x, x + kReach),
        Interval(x - kReach, x),
        Interval(x - kReach, x + kReach),
    };
}

Real slack(Real value)
{
    return kSlack * (1.0 + std::fabs(value));
}

}

std::string biyos::test::name_of(Operator op)
{
    return "operator " + std::to_string(static_cast<int>(op));
}

std::vector<Interval> biyos::test::narrowed(const Graph &graph,
                                            std::vector<Interval> nodes,
                                            const Tolerances &tolerances)
{
    std::vector<Interval> workspace(narrowing_space(graph), Interval::empty());
    narrow_children(graph, graph.size() - 1, tolerances, nodes, workspace);
    return nodes;
}

std::vector<Interval> biyos::test::narrowed_children(const Graph &graph,
                                                     Interval node,
                                                     const std::vector<Interval> &children,
                                                     const Tolerances &tolerances)
{
    std::vector<Interval> nodes(to_size(graph.size()), Interval::entire());
    const std::span<const Offset> offsets = graph.children(graph.size() - 1);
    for (std::size_t k = 0; k < offsets.size(); ++k)
    {
        nodes[to_size(offsets[k])] = children.at(k);
    }
    nodes.back() = node;
    nodes = narrowed(graph, nodes, tolerances);
    std::vector<Interval> found;
    for (const Offset offset : offsets)
    {
        found.push_back(nodes[to_size(offset)]);
    }
    return found;
}

std::vector<Interval> biyos::test::narrowed_children(Operator op,
                                                     Interval node,
                                                     const std::vector<Interval> &children)
{
    const Graph graph = operator_graph(op, plain(1.0));
    return narrowed_children(graph, node, children, default_tolerances());
}

Interval biyos::test::narrowed_child(Operator op, Interval node, Interval child, Real exponent)
{
    const Graph graph = operator_graph(op, plain(exponent));
    return narrowed_children(graph, node, {child}, default_tolerances()).front();
}

void biyos::test::expect_held(std::span<const Bracket> brackets)
{
    for (const Bracket &bracket : brackets)
    {
        const Interval node(bracket.lower, shifted(bracket.lower, 1));
        for (const Interval child : children_at(bracket.x))
        {
            const Interval found = narrowed_child(bracket.op, node, child, bracket.exponent);
            EXPECT_TRUE(holds(found, bracket.x, bracket.x))
                << name_of(bracket.op) << " at " << text(bracket.x);
        }
    }
}

testing::AssertionResult biyos::test::fits(Interval found, Real lower, Real upper)
{
    const testing::AssertionResult held = holds(found, lower, upper);
    return held ? within(found, lower - slack(lower), upper + slack(upper)) : held;
}
