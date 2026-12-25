#include "bounds.hpp"
#include "core/numbers.hpp"
#include "expr/analysis/curvature/domain.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "sampling.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace
{

using biyos::defined_nodes;
using biyos::Graph;
using biyos::Interval;
using biyos::Offset;
using biyos::Operator;
using biyos::Real;
using biyos::test::enclosures;
using biyos::test::interval_text;

constexpr Interval kPositive{1.0, 2.0};
constexpr Interval kNegative{-2.0, -1.0};
constexpr Interval kMixed{-1.0, 1.0};
constexpr Interval kNonnegative{0.0, 1.0};
constexpr Interval kZero{0.0, 0.0};

struct Pair
{
    Operator op;
    Interval first;
    Interval second;
    bool defined;
};

const std::array kPairs{
    Pair{Operator::Division, kMixed, kPositive, true},
    Pair{Operator::Division, kMixed, kNegative, true},
    Pair{Operator::Division, kPositive, kMixed, false},
    Pair{Operator::Division, kPositive, kNonnegative, false},
    Pair{Operator::Division, kPositive, kZero, false},
    Pair{Operator::Power, kPositive, kMixed, true},
    Pair{Operator::Power, kNonnegative, kNonnegative, true},
    Pair{Operator::Power, kNonnegative, kMixed, false},
    Pair{Operator::Power, kMixed, kPositive, false},
    Pair{Operator::Power, kMixed, {3.0, 3.0}, true},
    Pair{Operator::Power, kMixed, {0.5, 0.5}, false},
    Pair{Operator::Power, kNegative, {-1.0, -1.0}, true},
    Pair{Operator::Power, kMixed, {-1.0, -1.0}, false},
    Pair{Operator::Atan2, kZero, kZero, true},
    Pair{Operator::Min, kMixed, kMixed, true},
    Pair{Operator::Max, kMixed, kMixed, true},
};

struct Choice
{
    Interval condition;
    Interval then;
    Interval otherwise;
    bool defined;
};

const std::array kChoices{
    Choice{kPositive, kPositive, kNegative, true},
    Choice{kPositive, kNegative, kPositive, false},
    Choice{kZero, kNegative, kPositive, true},
    Choice{kZero, kPositive, kNegative, false},
    Choice{kNonnegative, kPositive, kPositive, true},
    Choice{kNonnegative, kPositive, kNegative, false},
    Choice{kNonnegative, kNegative, kPositive, false},
};

std::vector<bool> marks_over(const Graph &graph, std::span<const Interval> box)
{
    std::vector<bool> defined;
    defined_nodes(graph, enclosures(graph, box), defined);
    return defined;
}

bool root_defined(const Graph &graph, std::span<const Interval> box)
{
    return marks_over(graph, box).back();
}

Offset logarithm(Graph &graph, Offset child)
{
    return graph.add(Operator::Log, std::array{child});
}

Offset positive(Graph &graph, Offset child)
{
    const Offset zero = graph.add(Operator::Constant, 0.0, {});
    return graph.add(Operator::Greater, std::array{child, zero});
}

TEST(DomainTest, Pairs)
{
    for (const Pair &pair : kPairs)
    {
        SCOPED_TRACE(interval_text(pair.first) + " and " + interval_text(pair.second));
        Graph graph;
        const std::array children{graph.add_variable(0), graph.add_variable(1)};
        graph.add(pair.op, children);
        EXPECT_EQ(root_defined(graph, std::array{pair.first, pair.second}), pair.defined);
    }
}

TEST(DomainTest, Branches)
{
    for (const Choice &choice : kChoices)
    {
        SCOPED_TRACE(interval_text(choice.condition) + ", " + interval_text(choice.then) + ", " +
                     interval_text(choice.otherwise));
        Graph graph;
        const Offset condition = positive(graph, graph.add_variable(0));
        const Offset then = logarithm(graph, graph.add_variable(1));
        const Offset otherwise = logarithm(graph, graph.add_variable(2));
        graph.add(Operator::If, std::array{condition, then, otherwise});
        const std::array box{choice.condition, choice.then, choice.otherwise};
        EXPECT_EQ(root_defined(graph, box), choice.defined);
    }
}

TEST(DomainTest, Condition)
{
    Graph graph;
    const Offset condition = positive(graph, logarithm(graph, graph.add_variable(0)));
    const std::array children{condition, graph.add_variable(1), graph.add_variable(2)};
    graph.add(Operator::If, children);
    EXPECT_FALSE(root_defined(graph, std::array{kMixed, kPositive, kPositive}));
}

TEST(DomainTest, Inherited)
{
    Graph graph;
    const Offset x = graph.add_variable(0);
    const Offset root = graph.add(Operator::Sqrt, std::array{x});
    const Offset wave = graph.add(Operator::Cos, std::array{root});
    const Offset square = graph.add(Operator::ConstantPower, 2.0, std::array{x});
    graph.add_sum(0.0, std::array{wave, square}, std::array<Real, 2>{1.0, 1.0});
    const std::vector<bool> kept{true, true, true, true, true};
    const std::vector<bool> lost{true, false, false, true, false};
    EXPECT_EQ(marks_over(graph, std::array{kNonnegative}), kept);
    EXPECT_EQ(marks_over(graph, std::array{kMixed}), lost);
}

TEST(DomainTest, Buffer)
{
    Graph graph;
    std::vector<bool> defined(3, true);
    defined_nodes(graph, {}, defined);
    EXPECT_TRUE(defined.empty());
    logarithm(graph, logarithm(graph, graph.add_variable(0)));
    const std::vector<bool> lost{true, false, false};
    const std::vector<Interval> nodes = enclosures(graph, std::array{kMixed});
    for (const std::size_t size : {0U, 2U, 3U, 200U})
    {
        SCOPED_TRACE(size);
        defined.assign(size, true);
        defined_nodes(graph, nodes, defined);
        EXPECT_EQ(defined, lost);
    }
}

}
