#include "linalg/symbolic/assembly.hpp"

#include "core/numbers.hpp"
#include "graphs.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/columns/counts.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/merge.hpp"
#include "linalg/symbolic/stack.hpp"
#include "linalg/symbolic/supernodes.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/costs.hpp"
#include "symbolic/exact.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <utility>
#include <vector>

namespace
{

using biyos::Index;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::Permutation;
using biyos::linalg::symbolic::Assembly;
using biyos::linalg::symbolic::assembly_of;
using biyos::linalg::symbolic::Costs;
using biyos::linalg::symbolic::Counts;
using biyos::linalg::symbolic::fundamental;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::merged;
using biyos::linalg::symbolic::Node;
using biyos::linalg::symbolic::stack_of;
using biyos::linalg::symbolic::Supernodes;
using biyos::test::arrow;
using biyos::test::Case;
using biyos::test::cases;
using biyos::test::entries_of;
using biyos::test::Exact;
using biyos::test::exact_of;
using biyos::test::fundamental_of;
using biyos::test::kCosts;
using biyos::test::kUnmerged;
using biyos::test::postordered;
using biyos::test::rows_outside;

struct Built
{
    Exact before;
    Exact after;
    Assembly assembly;
};

Permutation moved(const Permutation &permutation, const std::vector<Index> &order)
{
    std::vector<Index> moved;
    for (const Index k : order)
    {
        moved.push_back(permutation.order()[to_size(k)]);
    }
    return Permutation(std::move(moved));
}

Built built(const Case &item, const Costs &costs)
{
    const Permutation permutation = postordered(item);
    Exact before = exact_of(item.pattern, permutation);
    const Supernodes supernodes = fundamental(before.parent, before.columns);
    const Counts counts{.rows = before.rows, .columns = before.columns};
    Assembly assembly = assembly_of(supernodes, merged(supernodes, counts, costs));
    Exact after = exact_of(item.pattern, moved(permutation, assembly.order));
    return {.before = std::move(before),
            .after = std::move(after),
            .assembly = std::move(assembly)};
}

std::vector<Index> nodes_of(const std::vector<Node> &nodes, Index size)
{
    std::vector<Index> of(to_size(size));
    for (std::size_t k = 0; k < nodes.size(); ++k)
    {
        for (Index j = nodes[k].start; j < nodes[k].stop; ++j)
        {
            of[to_size(j)] = to_index(k);
        }
    }
    return of;
}

void expect_tiled(const std::vector<Node> &nodes, Index size)
{
    Index start = 0;
    for (std::size_t k = 0; k < nodes.size(); ++k)
    {
        EXPECT_EQ(nodes[k].start, start);
        EXPECT_GT(nodes[k].stop, start);
        EXPECT_TRUE(nodes[k].parent == kRoot || nodes[k].parent > to_index(k));
        start = nodes[k].stop;
    }
    EXPECT_EQ(start, size);
}

void expect_fronts(const Built &result)
{
    const std::vector<Node> &nodes = result.assembly.nodes;
    const std::vector<Index> of = nodes_of(nodes, to_index(result.after.parent.size()));
    for (const Node &node : nodes)
    {
        const Index below = to_index(rows_outside(result.after, node.start, node.stop).size());
        EXPECT_EQ(node.front, node.columns() + below);
        EXPECT_EQ(node.contribution(), below);
        const Index p = result.after.parent[to_size(node.stop - 1)];
        EXPECT_EQ(node.parent, p == kRoot ? kRoot : of[to_size(p)]);
    }
}

void expect_whole(const Built &result)
{
    const std::vector<Index> of =
        nodes_of(result.assembly.nodes, to_index(result.after.parent.size()));
    const std::vector<Index> starts = fundamental_of(result.after);
    for (std::size_t s = 0; s + 1 < starts.size(); ++s)
    {
        EXPECT_EQ(of[to_size(starts[s])], of[to_size(starts[s + 1] - 1)]);
    }
}

}

TEST(AssemblyTest, Tiled)
{
    for (const Case &item : cases())
    {
        for (const Costs &costs : kCosts)
        {
            SCOPED_TRACE(item.name);
            const Built result = built(item, costs);
            expect_tiled(result.assembly.nodes, item.pattern.size());
        }
    }
}

TEST(AssemblyTest, Fronts)
{
    for (const Case &item : cases())
    {
        for (const Costs &costs : kCosts)
        {
            SCOPED_TRACE(item.name);
            expect_fronts(built(item, costs));
        }
    }
}

TEST(AssemblyTest, Equivalent)
{
    for (const Case &item : cases())
    {
        for (const Costs &costs : kCosts)
        {
            const Built result = built(item, costs);
            EXPECT_EQ(entries_of(result.after), entries_of(result.before)) << item.name;
            EXPECT_EQ(fundamental_of(result.after).size(), fundamental_of(result.before).size())
                << item.name;
        }
    }
}

TEST(AssemblyTest, Whole)
{
    for (const Case &item : cases())
    {
        for (const Costs &costs : kCosts)
        {
            SCOPED_TRACE(item.name);
            expect_whole(built(item, costs));
        }
    }
}

TEST(AssemblyTest, Fundamental)
{
    for (const Case &item : cases())
    {
        const Built result = built(item, kUnmerged);
        EXPECT_EQ(result.assembly.nodes.size() + 1, fundamental_of(result.after).size())
            << item.name;
    }
}

TEST(AssemblyTest, Star)
{
    const Permutation reversed({6, 5, 4, 3, 2, 1, 0});
    const Built result = built({"star", arrow(7), reversed}, {});
    const std::vector<Node> &nodes = result.assembly.nodes;
    ASSERT_EQ(nodes.size(), std::size_t{4});
    EXPECT_EQ(nodes.back().columns(), 4);
    EXPECT_EQ(nodes.back().front, 4);
    EXPECT_EQ(nodes.front().front, 2);
    EXPECT_EQ(stack_of(nodes), 19);
}
