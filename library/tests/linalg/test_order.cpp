#include "linalg/order/natural.hpp"
#include "linalg/order/order.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "graphs.hpp"
#include "held.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <ranges>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Offset;
using biyos::TimingTree;
using biyos::linalg::Natural;
using biyos::linalg::Ordering;
using biyos::linalg::Pattern;
using biyos::linalg::Permutation;
using biyos::test::arrow;
using biyos::test::filled;
using biyos::test::grid;
using biyos::test::held;
using biyos::test::refusal;

Permutation ordered(Ordering &ordering, const Pattern &graph, std::span<const Index> pairs = {})
{
    Env env;
    TimingTree tree;
    ordering.prepare(graph.size(), graph.entries());
    return ordering.order(graph, pairs, {env.stream(), tree});
}

std::string refused(std::vector<Index> pairs)
{
    Natural natural;
    return refusal([&] { ordered(natural, arrow(4), pairs); });
}

std::vector<Index> identity(Index n)
{
    std::vector<Index> order(static_cast<std::size_t>(n));
    std::iota(order.begin(), order.end(), Index{0});
    return order;
}

}

TEST(OrderTest, Natural)
{
    Natural natural;
    EXPECT_EQ(held(ordered(natural, grid(3)).order()), identity(9));
    EXPECT_EQ(held(ordered(natural, arrow(1)).order()), identity(1));
    EXPECT_FALSE(natural.capabilities().adjacent);
    EXPECT_FALSE(natural.capabilities().locked);
}

TEST(OrderTest, Empty)
{
    Natural natural;
    EXPECT_EQ(ordered(natural, Pattern(0, {0}, {})).size(), 0);
}

TEST(OrderTest, Pairs)
{
    Natural natural;
    const std::vector<Index> pairs{2, -1, 0, -1};
    EXPECT_EQ(held(ordered(natural, arrow(4), pairs).order()), identity(4));
}

TEST(OrderTest, PairCount)
{
    EXPECT_EQ(refused({-1, -1, -1}), "invalid argument: pairs: 3 partners for size 4");
}

TEST(OrderTest, PairRange)
{
    EXPECT_EQ(refused({-1, 4, -1, -1}), "invalid argument: pair of 1: partner 4 out of range");
    EXPECT_EQ(refused({-1, -1, -2, -1}), "invalid argument: pair of 2: partner -2 out of range");
    EXPECT_EQ(refused({-1, -1, -1, 4}), "invalid argument: pair of 3: partner 4 out of range");
}

TEST(OrderTest, PairSelf)
{
    EXPECT_EQ(refused({-1, -1, 2, -1}), "invalid argument: pair of 2: is itself");
}

TEST(OrderTest, PairElsewhere)
{
    EXPECT_EQ(refused({1, 2, 1, -1}), "invalid argument: pair of 0: partner 1 is paired elsewhere");
    EXPECT_EQ(refused({3, -1, -1, -1}),
              "invalid argument: pair of 0: partner 3 is paired elsewhere");
}

TEST(OrderTest, Timed)
{
    Env env;
    TimingTree tree;
    Natural natural;
    natural.prepare(4, 7);
    natural.order(arrow(4), {}, {env.stream(), tree});
    const auto named = [](const TimingTree::Node &node) { return node.name == "order"; };
    EXPECT_EQ(std::ranges::count_if(tree.nodes(), named), 1);
}

TEST(OrderTest, Filled)
{
    const Permutation reversed({5, 4, 3, 2, 1, 0});
    EXPECT_EQ(filled(arrow(6), Permutation(identity(6))), Offset{21});
    EXPECT_EQ(filled(arrow(6), reversed), Offset{11});
    EXPECT_EQ(filled(grid(2), Permutation(identity(4))), Offset{9});
    EXPECT_EQ(filled(grid(3), Permutation(identity(9))), Offset{29});
}
