#include "linalg/quotient/elimination.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "graphs.hpp"
#include "linalg/sparse/pattern.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::ErrorKind;
using biyos::Index;
using biyos::linalg::Pattern;
using biyos::linalg::quotient::Elimination;
using biyos::test::arrow;
using biyos::test::failure;
using biyos::test::Link;
using biyos::test::linked;
using biyos::test::scattered;

using Nodes = std::vector<Index>;

Nodes eliminated(const Pattern &graph)
{
    Elimination elimination;
    elimination.prepare(graph.size(), graph.entries());
    Nodes order(static_cast<std::size_t>(graph.size()), -1);
    elimination.run(graph, order);
    return order;
}

Pattern example()
{
    const std::vector<Link> links{{0, 3},
                                  {0, 5},
                                  {1, 4},
                                  {1, 5},
                                  {1, 8},
                                  {2, 4},
                                  {2, 5},
                                  {2, 6},
                                  {3, 6},
                                  {3, 7},
                                  {4, 6},
                                  {4, 8},
                                  {6, 7},
                                  {6, 8},
                                  {6, 9},
                                  {7, 8},
                                  {7, 9},
                                  {8, 9}};
    return linked(10, links);
}

Pattern hub(Index size)
{
    std::vector<Link> links{{1, 2}, {1, 3}, {2, 3}};
    for (Index i = 1; i < size; ++i)
    {
        links.push_back({0, i});
    }
    return linked(size, links);
}

Nodes slice(const Nodes &order, std::size_t first, std::size_t count)
{
    Nodes part(order.begin() + static_cast<std::ptrdiff_t>(first),
               order.begin() + static_cast<std::ptrdiff_t>(first + count));
    std::ranges::sort(part);
    return part;
}

}

TEST(EliminationTest, Example)
{
    const Nodes order = eliminated(example());
    EXPECT_EQ(Nodes(order.begin(), order.begin() + 6), (Nodes{0, 1, 2, 3, 4, 5}));
    EXPECT_EQ(slice(order, 6, 3), (Nodes{6, 7, 8}));
    EXPECT_EQ(order[9], 9);
}

TEST(EliminationTest, Scattered)
{
    EXPECT_EQ(eliminated(scattered(2973, 7, 12)), (Nodes{2, 0, 4, 5, 3, 6, 1}));
    EXPECT_EQ(eliminated(scattered(409, 8, 20)), (Nodes{5, 0, 2, 6, 1, 4, 7, 3}));
    EXPECT_EQ(eliminated(scattered(2104, 14, 55)),
              (Nodes{0, 2, 5, 1, 7, 9, 8, 12, 11, 13, 6, 3, 10, 4}));
    EXPECT_EQ(eliminated(scattered(1842, 52, 206)),
              (Nodes{45, 8,  10, 21, 18, 28, 41, 5,  39, 44, 38, 0,  6,  17, 3,  11, 25, 26,
                     34, 40, 2,  24, 20, 50, 47, 23, 12, 16, 48, 33, 29, 43, 51, 27, 15, 49,
                     46, 36, 9,  30, 7,  35, 19, 13, 31, 32, 4,  1,  42, 37, 22, 14}));
}

TEST(EliminationTest, Twins)
{
    const std::vector<Link> links{{0, 2}, {0, 3}, {1, 2}, {1, 3}};
    EXPECT_EQ(eliminated(linked(4, links)), (Nodes{0, 3, 2, 1}));
}

TEST(EliminationTest, Empty)
{
    EXPECT_EQ(eliminated(Pattern(0, {0}, {})), Nodes{});
    EXPECT_EQ(eliminated(arrow(1)), (Nodes{0}));
}

TEST(EliminationTest, Dense)
{
    const Nodes sparse = eliminated(hub(101));
    EXPECT_EQ(sparse[97], 0);
    EXPECT_EQ(slice(sparse, 98, 3), (Nodes{1, 2, 3}));
    const Nodes dense = eliminated(hub(102));
    EXPECT_EQ(dense[101], 0);
}

TEST(EliminationTest, Reuse)
{
    Elimination elimination;
    const Pattern first = example();
    const Pattern second = hub(10);
    elimination.prepare(10, first.entries());
    Nodes order(10);
    elimination.run(first, order);
    elimination.run(second, order);
    EXPECT_EQ(order, eliminated(second));
    elimination.run(first, order);
    EXPECT_EQ(order, eliminated(first));
}

TEST(EliminationTest, Repeat)
{
    Elimination elimination;
    const Pattern graph = hub(101);
    elimination.prepare(graph.size(), graph.entries());
    Nodes order(101);
    elimination.run(graph, order);
    elimination.run(graph, order);
    EXPECT_EQ(order, eliminated(graph));
}

TEST(EliminationTest, Unprepared)
{
    Elimination elimination;
    elimination.prepare(4, 7);
    Nodes order(4);
    const auto run = [&](const Pattern &graph) { elimination.run(graph, order); };
    const std::string refused = "internal error: minimum degree: was not prepared for the graph";
    EXPECT_EQ(failure([&] { run(arrow(5)); }, ErrorKind::Internal), refused);
    EXPECT_EQ(failure([&] { run(arrow(3)); }, ErrorKind::Internal), refused);
    EXPECT_EQ(failure([&] { run(hub(4)); }, ErrorKind::Internal), refused);
    Nodes short_order(3);
    EXPECT_EQ(failure([&] { elimination.run(arrow(4), short_order); }, ErrorKind::Internal),
              refused);
    Nodes long_order(5);
    EXPECT_EQ(failure([&] { elimination.run(arrow(4), long_order); }, ErrorKind::Internal),
              refused);
    run(arrow(4));
}

TEST(EliminationTest, Size)
{
    Elimination elimination;
    const std::string refused = "internal error: minimum degree: cannot hold a graph of that size";
    EXPECT_EQ(failure([&] { elimination.prepare(-1, 0); }, ErrorKind::Internal), refused);
    EXPECT_EQ(failure([&] { elimination.prepare(3, 2); }, ErrorKind::Internal), refused);
    elimination.prepare(3, 3);
}
