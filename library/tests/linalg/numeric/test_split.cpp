#include "linalg/numeric/split.hpp"

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/flops.hpp"
#include "linalg/symbolic/forest.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <span>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::linalg::numeric::kGrain;
using biyos::linalg::numeric::Split;
using biyos::linalg::symbolic::flops_of;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::Node;

constexpr Index kFront = 3000;
constexpr Index kFronts = 6;

std::vector<Index> listed(std::span<const Index> shelf)
{
    return {shelf.begin(), shelf.end()};
}

std::vector<Node> bush()
{
    return {{.start = 0, .stop = 1, .front = 3, .parent = 4},
            {.start = 1, .stop = 2, .front = 3, .parent = 4},
            {.start = 2, .stop = 3, .front = 3, .parent = 4},
            {.start = 3, .stop = 4, .front = 2, .parent = 4},
            {.start = 4, .stop = 8, .front = 4, .parent = kRoot}};
}

std::vector<Offset> flops_in(const std::vector<Node> &nodes)
{
    std::vector<Offset> flops;
    for (const Node &node : nodes)
    {
        flops.push_back(flops_of(node));
    }
    return flops;
}

TEST(SplitTest, Empty)
{
    const Split split;
    EXPECT_EQ(split.tasks(), 0);
    EXPECT_EQ(split.top(), 0);
    EXPECT_TRUE(split.shelf(split.top()).empty());
}

TEST(SplitTest, Small)
{
    const std::vector<Node> nodes{{.start = 0, .stop = 1, .front = 3, .parent = kRoot}};
    const Split split(nodes, flops_in(nodes), 1);
    EXPECT_EQ(split.tasks(), 0);
    EXPECT_EQ(listed(split.shelf(split.top())), (std::vector<Index>{0}));
    EXPECT_EQ(split.owner(0), split.top());
}

TEST(SplitTest, Grouped)
{
    const std::vector<Node> nodes = bush();
    const Split split(nodes, flops_in(nodes), 2);
    ASSERT_EQ(split.tasks(), 2);
    EXPECT_EQ(listed(split.shelf(0)), (std::vector<Index>{0, 1}));
    EXPECT_EQ(listed(split.shelf(1)), (std::vector<Index>{2, 3}));
    EXPECT_EQ(listed(split.shelf(split.top())), (std::vector<Index>{4}));
    EXPECT_EQ(split.owner(0), 0);
    EXPECT_EQ(split.owner(1), 0);
    EXPECT_EQ(split.owner(2), 1);
    EXPECT_EQ(split.owner(4), split.top());
}

TEST(SplitTest, Light)
{
    const std::vector<Node> nodes{{.start = 0, .stop = 1, .front = 3, .parent = 3},
                                  {.start = 1, .stop = 2, .front = 20, .parent = 3},
                                  {.start = 2, .stop = 3, .front = 2, .parent = 3},
                                  {.start = 3, .stop = 7, .front = 4, .parent = kRoot}};
    const Split split(nodes, flops_in(nodes), 8);
    ASSERT_EQ(split.tasks(), 1);
    EXPECT_EQ(listed(split.shelf(0)), (std::vector<Index>{0}));
    EXPECT_EQ(listed(split.shelf(split.top())), (std::vector<Index>{1, 2, 3}));
}

TEST(SplitTest, Default)
{
    std::vector<Node> nodes;
    for (Index leaf = 0; leaf < kFronts; ++leaf)
    {
        nodes.push_back({.start = leaf, .stop = leaf + 1, .front = kFront, .parent = kFronts});
    }
    nodes.push_back({.start = kFronts, .stop = kFronts + 1, .front = kFront, .parent = kRoot});
    const Split split(nodes, flops_in(nodes), kGrain);
    ASSERT_EQ(split.tasks(), 2);
    EXPECT_EQ(listed(split.shelf(0)), (std::vector<Index>{0, 1, 2}));
    EXPECT_EQ(listed(split.shelf(1)), (std::vector<Index>{3, 4, 5}));
    EXPECT_EQ(listed(split.shelf(split.top())), (std::vector<Index>{kFronts}));
}

TEST(SplitTest, Parents)
{
    const std::vector<Node> nodes{{.start = 0, .stop = 1, .front = 3, .parent = 1},
                                  {.start = 1, .stop = 2, .front = 5, .parent = 3},
                                  {.start = 2, .stop = 3, .front = 3, .parent = 3},
                                  {.start = 3, .stop = 7, .front = 4, .parent = kRoot}};
    const Split split(nodes, flops_in(nodes), 1);
    ASSERT_EQ(split.tasks(), 2);
    EXPECT_EQ(listed(split.shelf(0)), (std::vector<Index>{0}));
    EXPECT_EQ(listed(split.shelf(1)), (std::vector<Index>{2}));
    EXPECT_EQ(listed(split.shelf(split.top())), (std::vector<Index>{1, 3}));
    EXPECT_EQ(split.owner(1), split.top());
    EXPECT_EQ(split.owner(2), 1);
}

TEST(SplitTest, Subtree)
{
    const std::vector<Node> nodes{{.start = 0, .stop = 1, .front = 3, .parent = 1},
                                  {.start = 1, .stop = 2, .front = 3, .parent = 2},
                                  {.start = 2, .stop = 7, .front = 7, .parent = kRoot}};
    const Split split(nodes, flops_in(nodes), 16);
    ASSERT_EQ(split.tasks(), 1);
    EXPECT_EQ(listed(split.shelf(0)), (std::vector<Index>{0, 1}));
    EXPECT_EQ(listed(split.shelf(split.top())), (std::vector<Index>{2}));
}

TEST(SplitTest, Relative)
{
    const std::vector<Node> nodes{{.start = 0, .stop = 1, .front = 3, .parent = 2},
                                  {.start = 1, .stop = 2, .front = 3, .parent = 2},
                                  {.start = 2, .stop = 102, .front = 100, .parent = kRoot}};
    const Split split(nodes, flops_in(nodes), 1);
    ASSERT_EQ(split.tasks(), 1);
    EXPECT_EQ(listed(split.shelf(0)), (std::vector<Index>{0, 1}));
    EXPECT_EQ(listed(split.shelf(split.top())), (std::vector<Index>{2}));
}

TEST(SplitTest, Huge)
{
    const std::vector<Node> nodes{{.start = 0, .stop = 1, .front = 3, .parent = 2},
                                  {.start = 1, .stop = 2, .front = 3, .parent = 2},
                                  {.start = 2, .stop = 102, .front = 100, .parent = kRoot}};
    const Split split(nodes, flops_in(nodes), (std::numeric_limits<Offset>::max)());
    EXPECT_EQ(split.tasks(), 0);
}

TEST(SplitTest, Nested)
{
    const std::vector<Node> nodes{{.start = 0, .stop = 1, .front = 3, .parent = 1},
                                  {.start = 1, .stop = 2, .front = 3, .parent = 2},
                                  {.start = 2, .stop = 3, .front = 3, .parent = 3},
                                  {.start = 3, .stop = 103, .front = 100, .parent = kRoot}};
    const Split split(nodes, flops_in(nodes), 1);
    ASSERT_EQ(split.tasks(), 1);
    EXPECT_EQ(listed(split.shelf(0)), (std::vector<Index>{0, 1, 2}));
    EXPECT_EQ(listed(split.shelf(split.top())), (std::vector<Index>{3}));
}

TEST(SplitTest, Edge)
{
    const std::vector<Node> nodes{{.start = 0, .stop = 1, .front = 3, .parent = 1},
                                  {.start = 1, .stop = 2, .front = 3, .parent = 2},
                                  {.start = 2, .stop = 17, .front = 23, .parent = kRoot}};
    const Split split(nodes, flops_in(nodes), 1);
    ASSERT_EQ(split.tasks(), 1);
    EXPECT_EQ(listed(split.shelf(0)), (std::vector<Index>{0, 1}));
}

TEST(SplitTest, Given)
{
    const std::vector<Node> nodes = bush();
    const Split split(nodes, std::vector<Offset>{0, 0, 9, 9, 100}, 2);
    ASSERT_EQ(split.tasks(), 2);
    EXPECT_EQ(listed(split.shelf(0)), (std::vector<Index>{0, 1, 2}));
    EXPECT_EQ(listed(split.shelf(1)), (std::vector<Index>{3}));
}

TEST(SplitTest, Forest)
{
    const std::vector<Node> nodes{{.start = 0, .stop = 1, .front = 3, .parent = kRoot},
                                  {.start = 1, .stop = 2, .front = 3, .parent = 2},
                                  {.start = 2, .stop = 102, .front = 100, .parent = kRoot}};
    const Split split(nodes, flops_in(nodes), 1);
    ASSERT_EQ(split.tasks(), 2);
    EXPECT_EQ(listed(split.shelf(0)), (std::vector<Index>{0}));
    EXPECT_EQ(listed(split.shelf(1)), (std::vector<Index>{1}));
}

TEST(SplitTest, Between)
{
    const std::vector<Node> nodes{{.start = 0, .stop = 1, .front = 3, .parent = 3},
                                  {.start = 1, .stop = 21, .front = 20, .parent = 3},
                                  {.start = 21, .stop = 22, .front = 3, .parent = 3},
                                  {.start = 22, .stop = 122, .front = 100, .parent = kRoot}};
    const Split split(nodes, flops_in(nodes), 1);
    ASSERT_EQ(split.tasks(), 2);
    EXPECT_EQ(listed(split.shelf(0)), (std::vector<Index>{0}));
    EXPECT_EQ(listed(split.shelf(1)), (std::vector<Index>{2}));
    EXPECT_EQ(listed(split.shelf(split.top())), (std::vector<Index>{1, 3}));
}

}
