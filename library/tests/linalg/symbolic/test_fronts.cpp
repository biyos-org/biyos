#include "linalg/symbolic/fronts.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/columns/adjacency.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/merge.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/costs.hpp"
#include "symbolic/exact.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <set>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::Pattern;
using biyos::linalg::Permutation;
using biyos::linalg::symbolic::Adjacency;
using biyos::linalg::symbolic::analyse;
using biyos::linalg::symbolic::Costs;
using biyos::linalg::symbolic::Fronts;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::Node;
using biyos::linalg::symbolic::Settings;
using biyos::linalg::symbolic::Tree;
using biyos::test::Case;
using biyos::test::cases;
using biyos::test::Exact;
using biyos::test::exact_of;
using biyos::test::kCosts;
using biyos::test::kModest;
using biyos::test::natural_of;
using biyos::test::rows_outside;

Tree analysed(const Case &item, const Costs &costs)
{
    Env env;
    TimingTree tree;
    return analyse(item.pattern, item.permutation, Settings{.costs = costs}, {env.stream(), tree});
}

Fronts built(const Pattern &pattern, const Tree &tree)
{
    const Adjacency graph(pattern, tree.permutation.inverse());
    return Fronts(tree.nodes, graph, natural_of(tree.permutation.size()));
}

std::vector<Index> listed(std::span<const Index> items)
{
    return {items.begin(), items.end()};
}

std::vector<Index> expected(const Exact &exact, const Node &node)
{
    std::vector<Index> rows;
    for (Index k = node.start; k < node.stop; ++k)
    {
        rows.push_back(k);
    }
    for (const Index row : rows_outside(exact, node.start, node.stop))
    {
        rows.push_back(row);
    }
    return rows;
}

void expect_rows(const Case &item, const Tree &tree, const Fronts &fronts)
{
    const Exact exact = exact_of(item.pattern, tree.permutation);
    ASSERT_EQ(fronts.size(), to_index(tree.nodes.size()));
    for (Index node = 0; node < fronts.size(); ++node)
    {
        const Node &current = tree.nodes[to_size(node)];
        EXPECT_EQ(to_index(fronts.rows(node).size()), current.front);
        EXPECT_EQ(listed(fronts.rows(node)), expected(exact, current));
    }
}

void expect_map(const Tree &tree, const Fronts &fronts, Index c)
{
    const Node &child = tree.nodes[to_size(c)];
    const std::span<const Index> map = fronts.map(c);
    ASSERT_EQ(map.size(), to_size(child.contribution()));
    if (child.parent == kRoot)
    {
        return;
    }
    const std::span<const Index> below = fronts.rows(c).subspan(to_size(child.columns()));
    const std::span<const Index> parent = fronts.rows(child.parent);
    EXPECT_EQ(std::set<Index>(map.begin(), map.end()).size(), map.size());
    for (std::size_t i = 0; i < map.size(); ++i)
    {
        ASSERT_GE(map[i], 0);
        ASSERT_LT(to_size(map[i]), parent.size());
        EXPECT_EQ(parent[to_size(map[i])], below[i]);
    }
}

void expect_maps(const Tree &tree, const Fronts &fronts)
{
    for (Index c = 0; c < fronts.size(); ++c)
    {
        expect_map(tree, fronts, c);
    }
}

void expect_same(const Fronts &left, const Fronts &right)
{
    ASSERT_EQ(left.size(), right.size());
    for (Index node = 0; node < left.size(); ++node)
    {
        EXPECT_EQ(listed(left.rows(node)), listed(right.rows(node)));
        EXPECT_EQ(listed(left.map(node)), listed(right.map(node)));
    }
}

Permutation reversed_of(Index size)
{
    std::vector<Index> order;
    for (Index k = size; k-- > 0;)
    {
        order.push_back(k);
    }
    return Permutation(std::move(order));
}

Fronts relabelled(const Pattern &pattern, const Tree &tree)
{
    const Permutation labels = reversed_of(tree.permutation.size());
    std::vector<Index> inverse;
    for (const Index k : tree.permutation.inverse())
    {
        inverse.push_back(labels.order()[to_size(k)]);
    }
    return Fronts(tree.nodes, Adjacency(pattern, inverse), labels);
}

}

TEST(FrontTest, Exact)
{
    for (const Case &item : cases())
    {
        for (const Costs &costs : kCosts)
        {
            SCOPED_TRACE(item.name);
            const Tree tree = analysed(item, costs);
            expect_rows(item, tree, built(item.pattern, tree));
        }
    }
}

TEST(FrontTest, Map)
{
    for (const Case &item : cases())
    {
        for (const Costs &costs : kCosts)
        {
            SCOPED_TRACE(item.name);
            const Tree tree = analysed(item, costs);
            expect_maps(tree, built(item.pattern, tree));
        }
    }
}

TEST(FrontTest, Relabelled)
{
    for (const Case &item : cases())
    {
        SCOPED_TRACE(item.name);
        const Tree tree = analysed(item, kModest);
        expect_same(relabelled(item.pattern, tree), built(item.pattern, tree));
    }
}

TEST(FrontTest, Analysed)
{
    for (const Case &item : cases())
    {
        for (const Costs &costs : kCosts)
        {
            SCOPED_TRACE(item.name);
            const Tree tree = analysed(item, costs);
            expect_same(tree.fronts, built(item.pattern, tree));
        }
    }
}

TEST(FrontTest, Empty)
{
    const Pattern pattern(0, {0}, {});
    const Fronts fronts({}, Adjacency(pattern, {}), natural_of(0));
    EXPECT_EQ(fronts.size(), 0);
}
