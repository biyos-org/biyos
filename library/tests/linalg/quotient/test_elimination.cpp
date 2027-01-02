#include "linalg/quotient/elimination.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "draws.hpp"
#include "graphs.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::ErrorKind;
using biyos::Index;
using biyos::linalg::Pattern;
using biyos::linalg::Permutation;
using biyos::linalg::quotient::Elimination;
using biyos::test::arrow;
using biyos::test::below;
using biyos::test::diagonal;
using biyos::test::Engine;
using biyos::test::failure;
using biyos::test::filled;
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

Pattern pair(Index rows)
{
    std::vector<Link> links;
    for (Index i = 2; i < 2 + rows; ++i)
    {
        links.push_back({i, 0});
        links.push_back({i, 1});
    }
    return linked(2 + rows, links);
}

Pattern columns(std::uint64_t seed, Index size, Index rows, Index draws)
{
    Engine engine(seed);
    std::vector<Link> links;
    for (Index i = size; i < size + rows; ++i)
    {
        for (Index k = 0; k < draws; ++k)
        {
            links.push_back({i, below(engine, size)});
        }
    }
    return linked(size + rows, links);
}

Pattern twinned(std::uint64_t seed, Index size, Index rows, Index draws)
{
    Engine engine(seed);
    std::vector<Link> links;
    for (Index i = size; i < size + rows; ++i)
    {
        const Index count = 1 + below(engine, draws);
        for (Index k = 0; k < count; ++k)
        {
            const Index column = below(engine, size);
            links.push_back({i, column});
            if (column % 4 < 2)
            {
                links.push_back({i, column ^ 1});
            }
        }
    }
    return linked(size + rows, links);
}

Pattern band(std::uint64_t seed, Index size, Index width)
{
    Engine engine(seed);
    std::vector<Link> links;
    for (Index i = 1; i < size; ++i)
    {
        for (Index j = (std::max)(Index{0}, i - width); j < i; ++j)
        {
            if (below(engine, 5) > 0)
            {
                links.push_back({i, j});
            }
        }
    }
    return linked(size, links);
}

Pattern tree(std::uint64_t seed, Index size)
{
    Engine engine(seed);
    std::vector<Link> links;
    for (Index i = 1; i < size; ++i)
    {
        links.push_back({i, below(engine, i)});
    }
    return linked(size, links);
}

void join(std::vector<Link> &links, Index node, Index first, Index last)
{
    for (Index i = first; i < last; ++i)
    {
        links.push_back({i, node});
    }
}

Pattern overlapped()
{
    std::vector<Link> links{{3, 0}, {3, 1}, {3, 2}};
    join(links, 0, 5, 10);
    join(links, 1, 6, 11);
    join(links, 2, 11, 17);
    join(links, 3, 6, 11);
    join(links, 4, 17, 31);
    for (Index node = 5; node < 37; ++node)
    {
        join(links, node, (std::max)(node + 1, 17), 37);
    }
    return linked(37, links);
}

Nodes among(const Nodes &order, Index size)
{
    Nodes kept;
    std::ranges::copy_if(order, std::back_inserter(kept), [&](Index i) { return i < size; });
    return kept;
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
    EXPECT_EQ(eliminated(scattered(436, 8, 14)), (Nodes{1, 6, 5, 0, 7, 4, 2, 3}));
    EXPECT_EQ(eliminated(scattered(5, 10, 20)), (Nodes{5, 0, 1, 7, 8, 9, 2, 3, 4, 6}));
    EXPECT_EQ(eliminated(scattered(2728, 10, 20)), (Nodes{3, 5, 0, 1, 6, 9, 4, 2, 7, 8}));
    EXPECT_EQ(eliminated(scattered(528, 12, 24)), (Nodes{0, 1, 8, 10, 11, 3, 5, 9, 7, 4, 2, 6}));
    EXPECT_EQ(eliminated(scattered(2104, 14, 55)),
              (Nodes{0, 2, 5, 1, 7, 9, 8, 12, 11, 13, 6, 3, 10, 4}));
    EXPECT_EQ(eliminated(scattered(2548, 24, 72)),
              (Nodes{4, 12, 7,  16, 23, 1,  3,  5,  13, 15, 21, 2,
                     0, 11, 22, 17, 8,  10, 19, 14, 18, 20, 9,  6}));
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

TEST(EliminationTest, LateTwins)
{
    EXPECT_EQ(eliminated(pair(5)), (Nodes{2, 3, 4, 1, 0, 6, 5}));
}

TEST(EliminationTest, LateElement)
{
    EXPECT_EQ(eliminated(columns(355, 8, 24, 4)),
              (Nodes{23, 10, 17, 20, 30, 8,  9,  11, 12, 13, 14, 18, 19, 21, 22, 24,
                     26, 27, 28, 31, 15, 16, 25, 29, 3,  0,  2,  7,  5,  6,  4,  1}));
}

TEST(EliminationTest, LongColumns)
{
    EXPECT_EQ(among(eliminated(twinned(53, 30, 600, 4)), 30),
              (Nodes{9, 8,  7,  15, 11, 23, 6,  29, 28, 26, 19, 3,  18, 2,  1,
                     0, 22, 21, 20, 10, 27, 17, 16, 5,  4,  25, 24, 14, 13, 12}));
    EXPECT_EQ(among(eliminated(twinned(277, 30, 600, 4)), 30),
              (Nodes{1,  0,  7,  19, 5, 4,  17, 16, 22, 29, 28, 10, 15, 3, 23,
                     21, 20, 18, 26, 6, 14, 27, 2,  25, 24, 13, 12, 11, 9, 8}));
    EXPECT_EQ(among(eliminated(twinned(8, 30, 600, 4)), 30),
              (Nodes{5,  4,  10, 2,  22, 23, 26, 7,  29, 28, 3,  18, 15, 14, 11,
                     27, 19, 6,  25, 24, 21, 20, 13, 12, 17, 16, 9,  8,  1,  0}));
}

TEST(EliminationTest, Band)
{
    EXPECT_EQ(eliminated(band(82, 20, 8)),
              (Nodes{0, 1, 17, 18, 2, 3, 4, 5, 6, 7, 11, 12, 14, 8, 10, 13, 19, 15, 9, 16}));
}

TEST(EliminationTest, Overlap)
{
    const Nodes order = eliminated(overlapped());
    EXPECT_EQ(Nodes(order.begin(), order.begin() + 5), (Nodes{0, 1, 2, 3, 4}));
}

TEST(EliminationTest, Tree)
{
    for (std::uint64_t seed = 1; seed <= 20; ++seed)
    {
        const Pattern graph = tree(seed, 40);
        EXPECT_EQ(filled(graph, Permutation(eliminated(graph))), graph.entries());
    }
}

TEST(EliminationTest, Empty)
{
    EXPECT_EQ(eliminated(Pattern(0, {0}, {})), Nodes{});
    EXPECT_EQ(eliminated(arrow(1)), (Nodes{0}));
    EXPECT_EQ(eliminated(diagonal(3)), (Nodes{0, 1, 2}));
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
