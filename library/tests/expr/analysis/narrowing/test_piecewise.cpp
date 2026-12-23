#include "bounds.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "narrowed.hpp"
#include "tolerances.hpp"

#include <gtest/gtest.h>

#include <array>

namespace
{

using biyos::Graph;
using biyos::Interval;
using biyos::kInfinity;
using biyos::Operator;
using biyos::test::default_tolerances;
using biyos::test::exact;
using biyos::test::fits;
using biyos::test::narrowed_child;
using biyos::test::narrowed_children;

Interval narrowed_bend(Interval node, Interval child)
{
    return narrowed_child(Operator::PiecewiseLinear, node, child);
}

Interval narrowed_plateau(Interval node, Interval child)
{
    Graph graph;
    const std::array x{graph.add_variable(0)};
    graph.add_piecewise(
        graph.add_piecewise_linear(std::array{0.0, 1.0, 2.0}, std::array{0.0, 1.0, 1.0}),
        x);
    return narrowed_children(graph, node, {child}, default_tolerances()).front();
}

}

TEST(NarrowingTest, Segments)
{
    EXPECT_TRUE(fits(narrowed_bend({2.0, 2.75}, {-2.0, 9.0}), 3.0, 4.0));
    EXPECT_TRUE(fits(narrowed_bend({3.0, 5.0}, {-9.0, 0.0}), -5.0, -3.5));
    EXPECT_TRUE(fits(narrowed_bend({3.0, 5.0}, {-9.0, 9.0}), -5.0, 7.0));
    EXPECT_TRUE(fits(narrowed_bend({-1.0, -1.0}, {-9.0, 9.0}), -0.5, -0.5));
    EXPECT_TRUE(fits(narrowed_bend({0.5, 1.0}, {-9.0, 9.0}), -2.0, 5.0 / 3));
    EXPECT_TRUE(narrowed_bend({-5.0, -2.0}, {-9.0, 9.0}).is_empty());
    EXPECT_TRUE(narrowed_bend({3.0, 5.0}, {-1.0, 1.0}).is_empty());
}

TEST(NarrowingTest, Plateau)
{
    EXPECT_TRUE(exact(narrowed_plateau({1.0, 1.0}, {1.5, 9.0}), 1.5, 9.0));
    EXPECT_TRUE(fits(narrowed_plateau({1.0, 1.0}, {-9.0, 9.0}), 1.0, 9.0));
    EXPECT_TRUE(fits(narrowed_plateau({1.0, 3.0}, {-9.0, kInfinity}), 1.0, kInfinity));
    EXPECT_TRUE(fits(narrowed_plateau({-3.0, 0.5}, {-9.0, 9.0}), -3.0, 0.5));
    EXPECT_TRUE(narrowed_plateau({2.0, 3.0}, {-9.0, 9.0}).is_empty());
}
