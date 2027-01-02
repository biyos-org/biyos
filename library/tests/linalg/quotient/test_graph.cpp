#include "linalg/quotient/graph.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "graphs.hpp"
#include "held.hpp"
#include "linalg/sparse/pattern.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <span>
#include <vector>

namespace
{

using biyos::ErrorKind;
using biyos::Index;
using biyos::linalg::quotient::Graph;
using biyos::linalg::quotient::State;
using biyos::test::arrow;
using biyos::test::failure;
using biyos::test::held;
using biyos::test::Link;
using biyos::test::linked;
using biyos::test::loaded;

using Nodes = std::vector<Index>;

constexpr Index kSparse = 16;

Nodes listed(const Graph &graph, Index node)
{
    return held(graph.list(node));
}

Graph path(Index size)
{
    std::vector<Link> links;
    for (Index i = 1; i < size; ++i)
    {
        links.push_back({.row = i, .column = i - 1});
    }
    return loaded(linked(size, links), kSparse);
}

}

TEST(GraphTest, Load)
{
    const Graph graph = loaded(arrow(4), kSparse);
    EXPECT_EQ(listed(graph, 0), (Nodes{1, 2, 3}));
    EXPECT_EQ(listed(graph, 2), (Nodes{0}));
    EXPECT_EQ(graph.adjacent(0), 3);
    EXPECT_EQ(graph.adjacent(3), 1);
    EXPECT_EQ(graph.state(1), State::Variable);
}

TEST(GraphTest, Dense)
{
    const Graph graph = loaded(arrow(4), 2);
    EXPECT_EQ(graph.state(0), State::Dense);
    EXPECT_EQ(graph.state(1), State::Variable);
    EXPECT_TRUE(listed(graph, 0).empty());
    EXPECT_TRUE(listed(graph, 1).empty());
    EXPECT_EQ(loaded(arrow(4), 3).state(0), State::Variable);
}

TEST(GraphTest, Reload)
{
    Graph graph = loaded(arrow(4), 2);
    graph.load(arrow(4), kSparse);
    EXPECT_EQ(graph.state(0), State::Variable);
    EXPECT_EQ(listed(graph, 3), (Nodes{0}));
}

TEST(GraphTest, Close)
{
    Graph graph = path(3);
    const std::span<Index> top = graph.open(2);
    top[0] = 2;
    top[1] = 0;
    graph.close(1, 2);
    EXPECT_EQ(listed(graph, 1), (Nodes{2, 0}));
    EXPECT_EQ(graph.adjacent(1), 2);
    EXPECT_EQ(listed(graph, 0), (Nodes{1}));
}

TEST(GraphTest, Resize)
{
    Graph graph = path(3);
    graph.resize(1, 1, 1);
    EXPECT_EQ(listed(graph, 1), (Nodes{0}));
    EXPECT_EQ(graph.adjacent(1), 1);
}

TEST(GraphTest, Elements)
{
    Graph graph = path(3);
    graph.resize(1, 1, 2);
    EXPECT_EQ(held(graph.elements(1)), (Nodes{2}));
    EXPECT_TRUE(graph.elements(0).empty());
}

TEST(GraphTest, Fits)
{
    Graph graph = path(4);
    graph.mark(1, State::Merged);
    graph.open(11);
    EXPECT_EQ(listed(graph, 0), (Nodes{1}));
}

TEST(GraphTest, Tidy)
{
    Graph graph = loaded(arrow(6), kSparse);
    graph.mark(1, State::Element);
    graph.absorb(2, 1);
    graph.absorb(3, 2);
    graph.mark(4, State::Merged);
    graph.tidy(0);
    EXPECT_EQ(listed(graph, 0), (Nodes{5, 1}));
    EXPECT_EQ(graph.adjacent(0), 1);
}

TEST(GraphTest, Trim)
{
    Graph graph = loaded(arrow(7), kSparse);
    graph.mark(1, State::Merged);
    graph.mark(3, State::Merged);
    graph.mark(6, State::Merged);
    graph.trim(0, 4);
    EXPECT_EQ(listed(graph, 0), (Nodes{2, 4, 5, 6}));
    EXPECT_EQ(graph.adjacent(0), 4);
    graph.trim(0, 0);
    EXPECT_EQ(listed(graph, 0), (Nodes{2, 4, 5, 6}));
}

TEST(GraphTest, Compact)
{
    Graph graph = path(4);
    graph.mark(1, State::Merged);
    graph.mark(2, State::Element);
    EXPECT_EQ(graph.open(15).size(), 15);
    EXPECT_EQ(listed(graph, 0), Nodes{});
    EXPECT_EQ(listed(graph, 2), (Nodes{3}));
    EXPECT_EQ(graph.adjacent(2), 1);
    EXPECT_EQ(listed(graph, 3), (Nodes{2}));
    EXPECT_EQ(graph.adjacent(3), 0);
}

TEST(GraphTest, CompactElements)
{
    Graph graph = path(4);
    graph.mark(1, State::Element);
    graph.absorb(3, 1);
    graph.resize(0, 0, 1);
    EXPECT_EQ(graph.open(13).size(), 13);
    EXPECT_EQ(listed(graph, 0), (Nodes{1}));
    EXPECT_EQ(graph.adjacent(0), 0);
    EXPECT_EQ(listed(graph, 1), (Nodes{0, 2}));
    EXPECT_EQ(listed(graph, 2), (Nodes{1}));
}

TEST(GraphTest, CompactMoved)
{
    std::vector<Link> links;
    for (Index i = 0; i < 5; ++i)
    {
        links.push_back({.row = 5, .column = i});
    }
    Graph graph = loaded(linked(6, links), kSparse);
    const std::span<Index> top = graph.open(3);
    top[0] = 1;
    top[1] = 2;
    top[2] = 3;
    graph.close(0, 3);
    EXPECT_EQ(graph.open(15).size(), 15);
    EXPECT_EQ(listed(graph, 0), (Nodes{1, 2, 3}));
    EXPECT_EQ(listed(graph, 1), (Nodes{5}));
    EXPECT_EQ(listed(graph, 5), (Nodes{0, 1, 2, 3, 4}));
}

TEST(GraphTest, Room)
{
    Graph graph = path(4);
    EXPECT_EQ(failure([&] { graph.open(15); }, ErrorKind::Internal),
              "internal error: quotient graph: ran out of room");
}
