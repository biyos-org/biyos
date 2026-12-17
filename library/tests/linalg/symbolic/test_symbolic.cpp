#include "linalg/symbolic/analyse.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "graphs.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/stack.hpp"
#include "refusal.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/exact.hpp"
#include "symbolic/simulation.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numeric>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Offset;
using biyos::Real;
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::Pattern;
using biyos::linalg::Permutation;
using biyos::linalg::symbolic::analyse;
using biyos::linalg::symbolic::Children;
using biyos::linalg::symbolic::fill_of;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::Node;
using biyos::linalg::symbolic::Settings;
using biyos::linalg::symbolic::Sizes;
using biyos::linalg::symbolic::Tree;
using biyos::test::arrow;
using biyos::test::Case;
using biyos::test::cases;
using biyos::test::entries_of;
using biyos::test::Exact;
using biyos::test::exact_of;
using biyos::test::filled;
using biyos::test::flops_of;
using biyos::test::fundamental_of;
using biyos::test::grid;
using biyos::test::natural_of;
using biyos::test::refusal;
using biyos::test::simulated;

constexpr Index kNemins[] = {1, 2, 5, 16};

Tree analysed(const Pattern &pattern, const Permutation &permutation, const Settings &settings)
{
    Env env;
    TimingTree tree;
    return analyse(pattern, permutation, settings, {env.stream(), tree});
}

std::string refused(const Permutation &permutation, const Settings &settings)
{
    return refusal([&] { analysed(arrow(4), permutation, settings); });
}

void expect_topological(const std::vector<Index> &parent)
{
    for (std::size_t j = 0; j < parent.size(); ++j)
    {
        EXPECT_TRUE(parent[j] == kRoot || parent[j] > to_index(j));
    }
}

void expect_postordered(const std::vector<Index> &parent)
{
    std::vector<Index> lowest(parent.size());
    std::vector<Index> sizes(parent.size(), 1);
    std::iota(lowest.begin(), lowest.end(), Index{0});
    for (std::size_t j = 0; j < parent.size(); ++j)
    {
        const Index p = parent[j];
        EXPECT_EQ(to_index(j) - lowest[j] + 1, sizes[j]);
        if (p != kRoot)
        {
            lowest[to_size(p)] = (std::min)(lowest[to_size(p)], lowest[j]);
            sizes[to_size(p)] += sizes[j];
        }
    }
}

std::vector<Index> parents_of(const std::vector<Node> &nodes)
{
    std::vector<Index> parent;
    for (const Node &node : nodes)
    {
        parent.push_back(node.parent);
    }
    return parent;
}

std::vector<Sizes> sizes_of(const std::vector<Node> &nodes)
{
    std::vector<Sizes> sizes;
    for (const Node &node : nodes)
    {
        sizes.push_back({.front = node.front, .contribution = node.contribution()});
    }
    return sizes;
}

void expect_exact(const Case &item, const Tree &tree)
{
    const Exact exact = exact_of(item.pattern, tree.permutation);
    EXPECT_EQ(tree.parent, exact.parent);
    EXPECT_EQ(tree.counts.rows, exact.rows);
    EXPECT_EQ(tree.counts.columns, exact.columns);
    EXPECT_EQ(tree.statistics.entries, entries_of(exact));
    EXPECT_EQ(tree.statistics.entries, filled(item.pattern, item.permutation));
    expect_topological(tree.parent);
    const std::vector<Index> parent = parents_of(tree.nodes);
    expect_postordered(parent);
    EXPECT_EQ(tree.statistics.stack, simulated(Children(parent), sizes_of(tree.nodes)));
    EXPECT_EQ(tree.statistics.supernodes, to_index(tree.nodes.size()));
}

}

TEST(SymbolicTest, Exact)
{
    for (const Case &item : cases())
    {
        for (const Index nemin : kNemins)
        {
            SCOPED_TRACE(item.name);
            expect_exact(item, analysed(item.pattern, item.permutation, {.nemin = nemin}));
        }
    }
}

TEST(SymbolicTest, Fundamental)
{
    for (const Case &item : cases())
    {
        const Tree tree = analysed(item.pattern, item.permutation, {.nemin = 1});
        const Exact exact = exact_of(item.pattern, tree.permutation);
        const std::vector<Index> starts = fundamental_of(exact);
        ASSERT_EQ(tree.nodes.size() + 1, starts.size()) << item.name;
        for (std::size_t k = 0; k < tree.nodes.size(); ++k)
        {
            EXPECT_EQ(tree.nodes[k].start, starts[k]) << item.name;
        }
        EXPECT_EQ(tree.statistics.stored, tree.statistics.entries) << item.name;
        EXPECT_EQ(tree.statistics.flops, flops_of(exact)) << item.name;
    }
}

TEST(SymbolicTest, Amalgamated)
{
    for (const Case &item : cases())
    {
        const Tree fine = analysed(item.pattern, item.permutation, {.nemin = 1});
        const Tree coarse = analysed(item.pattern, item.permutation, {.nemin = 16});
        EXPECT_LE(coarse.nodes.size(), fine.nodes.size()) << item.name;
        EXPECT_GE(coarse.statistics.stored, fine.statistics.stored) << item.name;
        EXPECT_GE(coarse.statistics.front, fine.statistics.front) << item.name;
        EXPECT_EQ(coarse.statistics.entries, fine.statistics.entries) << item.name;
    }
}

TEST(SymbolicTest, Nemin)
{
    const Permutation reversed({6, 5, 4, 3, 2, 1, 0});
    EXPECT_EQ(analysed(arrow(7), reversed, {.nemin = 1}).nodes.size(), std::size_t{7});
    EXPECT_EQ(analysed(arrow(7), reversed, {.nemin = 4}).nodes.size(), std::size_t{4});
}

TEST(SymbolicTest, Slack)
{
    const Tree tree = analysed(grid(6), natural_of(36), {.slack = 0.5});
    EXPECT_DOUBLE_EQ(tree.slack, 0.5);
}

TEST(SymbolicTest, Empty)
{
    const Tree tree = analysed(Pattern(0, {0}, {}), natural_of(0), {});
    EXPECT_EQ(tree.permutation.size(), 0);
    EXPECT_TRUE(tree.nodes.empty());
    EXPECT_EQ(tree.statistics.entries, Offset{0});
    EXPECT_EQ(tree.statistics.stack, Offset{0});
    EXPECT_EQ(tree.statistics.depth, 0);
}

TEST(SymbolicTest, Fill)
{
    for (const Case &item : cases())
    {
        EXPECT_EQ(fill_of(item.pattern, item.permutation), filled(item.pattern, item.permutation))
            << item.name;
    }
    EXPECT_EQ(fill_of(Pattern(0, {0}, {}), natural_of(0)), Offset{0});
}

TEST(SymbolicTest, Refusals)
{
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    const Real infinity = std::numeric_limits<Real>::infinity();
    const std::string ratio = " is not a finite nonnegative ratio";
    EXPECT_EQ(refused(natural_of(3), {}), "invalid argument: permutation: size 3 for size 4");
    EXPECT_EQ(refused(natural_of(4), {.nemin = 0}), "invalid argument: nemin: 0 is below 1");
    EXPECT_EQ(refused(natural_of(4), {.slack = -0.5}), "invalid argument: slack: -0.5" + ratio);
    EXPECT_EQ(refused(natural_of(4), {.slack = nan}), "invalid argument: slack: nan" + ratio);
    EXPECT_EQ(refused(natural_of(4), {.slack = infinity}), "invalid argument: slack: inf" + ratio);
}

TEST(SymbolicTest, Timed)
{
    Env env;
    TimingTree tree;
    analyse(arrow(4), natural_of(4), {}, {env.stream(), tree});
    const auto named = [](const TimingTree::Node &node) { return node.name == "analyse"; };
    EXPECT_EQ(std::ranges::count_if(tree.nodes(), named), 1);
}
