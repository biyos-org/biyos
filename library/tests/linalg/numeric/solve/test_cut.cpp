#include "linalg/numeric/solve/cut.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "draws.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace
{

using biyos::Index;
using biyos::kLargestIndex;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::numeric::Costs;
using biyos::linalg::numeric::Cut;
using biyos::linalg::symbolic::Children;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::Node;
using biyos::linalg::symbolic::parents_of;
using biyos::test::below;
using biyos::test::Engine;

using Indices = std::vector<Index>;

constexpr Costs kCosts{.part = 2, .tree = 0};
constexpr Index kLeaf = 8;
constexpr Index kHalf = 4;
constexpr Index kTall = 20;
constexpr Index kQuarter = Index{1} << 16;
constexpr std::uint64_t kSeed = 21;
constexpr Index kTrees = 200;

struct Front
{
    Index rows;
    Index parent;
    Index columns = 1;
};

std::vector<Node> nodes_of(const std::vector<Front> &fronts)
{
    std::vector<Node> nodes;
    Index start = 0;
    for (const Front &front : fronts)
    {
        const Index stop = start + front.columns;
        nodes.push_back(
            {.start = start, .stop = stop, .front = front.rows, .parent = front.parent});
        start = stop;
    }
    return nodes;
}

Cut cut_of(const std::vector<Front> &fronts, const Costs &costs)
{
    const std::vector<Node> nodes = nodes_of(fronts);
    return Cut(nodes, Children(parents_of(nodes)), costs);
}

Indices listed(std::span<const Index> items)
{
    return {items.begin(), items.end()};
}

std::vector<Indices> parts_of(const Cut &cut)
{
    std::vector<Indices> parts;
    for (Index part = 0; part < cut.parts(); ++part)
    {
        parts.push_back(listed(cut.nodes(part)));
    }
    return parts;
}

Indices above_of(const Cut &cut)
{
    Indices above;
    for (Index part = 0; part < cut.parts(); ++part)
    {
        above.push_back(cut.above(part));
    }
    return above;
}

Indices owners_of(const Cut &cut, std::size_t nodes)
{
    Indices owners(nodes, kRoot);
    for (Index part = 0; part < cut.parts(); ++part)
    {
        for (const Index node : cut.nodes(part))
        {
            EXPECT_EQ(owners[to_size(node)], kRoot) << node;
            owners[to_size(node)] = part;
        }
    }
    return owners;
}

void expect_closed(const Cut &cut, const std::vector<Front> &fronts)
{
    const Indices owners = owners_of(cut, fronts.size());
    for (std::size_t s = 0; s < fronts.size(); ++s)
    {
        ASSERT_NE(owners[s], kRoot) << s;
        const Index parent = fronts[s].parent;
        if (parent == kRoot || owners[to_size(parent)] != owners[s])
        {
            EXPECT_EQ(cut.above(owners[s]), parent) << s;
        }
    }
    for (Index part = 0; part < cut.parts(); ++part)
    {
        EXPECT_TRUE(std::ranges::is_sorted(cut.nodes(part)));
        const Index above = cut.above(part);
        if (above != kRoot)
        {
            EXPECT_GT(owners[to_size(above)], part);
            EXPECT_EQ(std::ranges::count(cut.below(above), part), 1);
        }
    }
}

std::vector<Front> drawn_tree(Engine &engine)
{
    std::vector<Front> fronts(to_size(1 + below(engine, 60)));
    const Index size = to_index(fronts.size());
    for (Index node = 0; node < size; ++node)
    {
        const Index next = node + 1 + below(engine, 8);
        const Index columns = 1 + below(engine, 3);
        fronts[to_size(node)] = {.rows = columns + below(engine, 30),
                                 .parent = next < size ? next : kRoot,
                                 .columns = columns};
    }
    return fronts;
}

}

TEST(CutTest, Empty)
{
    EXPECT_EQ(cut_of({}, kCosts).parts(), 0);
}

TEST(CutTest, Single)
{
    const Cut cut = cut_of({{.rows = 1, .parent = kRoot}}, kCosts);
    EXPECT_EQ(parts_of(cut), (std::vector<Indices>{{0}}));
    EXPECT_EQ(above_of(cut), (Indices{kRoot}));
    EXPECT_TRUE(cut.below(0).empty());
}

TEST(CutTest, Groups)
{
    std::vector<Front> fronts(7, {.rows = kLeaf, .parent = 7});
    fronts.push_back({.rows = 1, .parent = kRoot});
    const Cut cut = cut_of(fronts, kCosts);
    EXPECT_EQ(parts_of(cut), (std::vector<Indices>{{0, 1, 2}, {3, 4, 5}, {6, 7}}));
    EXPECT_EQ(above_of(cut), (Indices{7, 7, kRoot}));
    EXPECT_EQ(listed(cut.below(7)), (Indices{0, 1}));
    EXPECT_TRUE(cut.below(0).empty());
}

TEST(CutTest, Wide)
{
    std::vector<Front> fronts(7, {.rows = kLeaf, .parent = 7});
    fronts.push_back({.rows = kTall, .parent = kRoot});
    EXPECT_EQ(cut_of(fronts, kCosts).parts(), 1);
}

TEST(CutTest, Apart)
{
    const Cut cut = cut_of({{.rows = kLeaf, .parent = 4},
                            {.rows = kTall, .parent = 4},
                            {.rows = kLeaf, .parent = 4},
                            {.rows = kLeaf, .parent = 4},
                            {.rows = 1, .parent = kRoot}},
                           kCosts);
    EXPECT_EQ(parts_of(cut), (std::vector<Indices>{{1}, {0, 2, 3}, {4}}));
    EXPECT_EQ(above_of(cut), (Indices{4, 4, kRoot}));
}

TEST(CutTest, Least)
{
    std::vector<Front> fronts{{.rows = kLeaf, .parent = 4},
                              {.rows = kLeaf, .parent = 4},
                              {.rows = kHalf, .parent = 4},
                              {.rows = kTall, .parent = 4},
                              {.rows = 1, .parent = kRoot}};
    EXPECT_EQ(parts_of(cut_of(fronts, kCosts)), (std::vector<Indices>{{0, 1, 2}, {3}, {4}}));
    fronts[2].rows = kHalf - 1;
    EXPECT_EQ(parts_of(cut_of(fronts, kCosts)), (std::vector<Indices>{{0, 1, 2, 3, 4}}));
}

TEST(CutTest, Chain)
{
    std::vector<Front> fronts;
    for (Index node = 1; node < 50; ++node)
    {
        fronts.push_back({.rows = kTall, .parent = node});
    }
    fronts.push_back({.rows = kTall, .parent = kRoot});
    EXPECT_EQ(cut_of(fronts, kCosts).parts(), 1);
}

TEST(CutTest, Fed)
{
    std::vector<Front> fronts;
    for (const Index front : {3, 7, 11})
    {
        fronts.insert(fronts.end(), 3, {.rows = kLeaf, .parent = front});
        fronts.push_back({.rows = 1, .parent = front + 4});
    }
    fronts.back().parent = kRoot;
    const Cut cut = cut_of(fronts, kCosts);
    EXPECT_EQ(parts_of(cut), (std::vector<Indices>{{0, 1, 2, 3}, {4, 5, 6}, {8, 9, 10}, {7, 11}}));
    EXPECT_EQ(above_of(cut), (Indices{7, 7, 11, kRoot}));
    EXPECT_EQ(listed(cut.below(7)), (Indices{0, 1}));
    EXPECT_EQ(listed(cut.below(11)), (Indices{2}));
}

TEST(CutTest, Roots)
{
    const std::vector<Front> fronts(5, {.rows = kHalf, .parent = kRoot});
    const Cut cut = cut_of(fronts, kCosts);
    EXPECT_EQ(parts_of(cut), (std::vector<Indices>{{0, 1}, {2, 3}, {4}}));
    EXPECT_EQ(above_of(cut), (Indices{kRoot, kRoot, kRoot}));
}

TEST(CutTest, Share)
{
    std::vector<Front> fronts{{.rows = 10, .parent = kRoot},
                              {.rows = 10, .parent = kRoot},
                              {.rows = 11, .parent = kRoot},
                              {.rows = 100, .parent = kRoot, .columns = 100}};
    EXPECT_EQ(parts_of(cut_of(fronts, kCosts)), (std::vector<Indices>{{0}, {1}, {2}, {3}}));
    fronts.back().rows = 220;
    EXPECT_EQ(parts_of(cut_of(fronts, kCosts)), (std::vector<Indices>{{0, 1, 2}, {3}}));
}

TEST(CutTest, Bound)
{
    const std::vector<Front> fronts{{.rows = 63, .parent = kRoot},
                                    {.rows = 64, .parent = kRoot},
                                    {.rows = 690, .parent = kRoot, .columns = 100}};
    EXPECT_EQ(parts_of(cut_of(fronts, kCosts)), (std::vector<Indices>{{0}, {1}, {2}}));
}

TEST(CutTest, Forked)
{
    std::vector<Front> fronts;
    for (const Index front : {6, 13})
    {
        fronts.insert(fronts.end(), 6, {.rows = kLeaf, .parent = front});
        fronts.push_back({.rows = 1, .parent = 14});
    }
    fronts.push_back({.rows = 1, .parent = kRoot});
    EXPECT_EQ(
        parts_of(cut_of(fronts, kCosts)),
        (std::vector<Indices>{{0, 1, 2}, {3, 4, 5}, {6}, {7, 8, 9}, {10, 11, 12}, {13}, {14}}));
}

TEST(CutTest, Small)
{
    std::vector<Front> fronts{{.rows = kQuarter - 1, .parent = 2},
                              {.rows = kQuarter - 1, .parent = 2},
                              {.rows = 1, .parent = kRoot}};
    EXPECT_EQ(parts_of(cut_of(fronts, {})), (std::vector<Indices>{{0, 1, 2}}));
    fronts.front().rows = kQuarter;
    EXPECT_EQ(parts_of(cut_of(fronts, {})), (std::vector<Indices>{{0}, {1}, {2}}));
}

TEST(CutTest, Saturated)
{
    const Node node{.start = 0, .stop = kLargestIndex / 2, .front = kLargestIndex, .parent = kRoot};
    const std::vector<Node> nodes(64, node);
    EXPECT_EQ(Cut(nodes, Children(parents_of(nodes))).parts(), 64);
}

TEST(CutTest, Drawn)
{
    Engine engine{kSeed};
    for (Index tree = 0; tree < kTrees; ++tree)
    {
        SCOPED_TRACE(tree);
        const std::vector<Front> fronts = drawn_tree(engine);
        expect_closed(cut_of(fronts, kCosts), fronts);
        expect_closed(cut_of(fronts, {.part = 1 + below(engine, 40), .tree = 500}), fronts);
    }
}
