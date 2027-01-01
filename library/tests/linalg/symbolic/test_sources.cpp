#include "linalg/symbolic/sources.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/fronts.hpp"
#include "linalg/symbolic/merge.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/costs.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Offset;
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::symbolic::analyse;
using biyos::linalg::symbolic::Costs;
using biyos::linalg::symbolic::Fronts;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::Node;
using biyos::linalg::symbolic::postpone;
using biyos::linalg::symbolic::replaces;
using biyos::linalg::symbolic::Source;
using biyos::linalg::symbolic::Sources;
using biyos::linalg::symbolic::Tree;
using biyos::test::Case;
using biyos::test::cases;
using biyos::test::kCosts;
using biyos::test::kUnmerged;

using List = std::vector<std::array<Index, 3>>;

struct Expected
{
    std::vector<bool> pending;
    std::vector<List> sources;
};

struct Seen
{
    Index pending = 0;
    Index leaves = 0;
    Index chained = 0;
    Index split = 0;
    Index settled = 0;
};

Tree analysed(const Case &item, const Costs &costs)
{
    Env env;
    TimingTree timings;
    return analyse(item.pattern, item.permutation, {.costs = costs}, {env.stream(), timings});
}

Index before(std::span<const Index> rows, Index stop)
{
    return static_cast<Index>(std::ranges::count_if(rows, [=](Index row) { return row < stop; }));
}

bool inside(const std::vector<Node> &nodes, Index node, Index root)
{
    Index at = node;
    while (at != kRoot && at != root)
    {
        at = nodes[to_size(at)].parent;
    }
    return at == root;
}

Offset held_by(const std::vector<Node> &nodes, const Fronts &fronts, Index node)
{
    Offset held = 0;
    for (Index d = 0; d <= node; ++d)
    {
        if (inside(nodes, d, node))
        {
            const std::span<const Index> rows = fronts.rows(d);
            const Index left = to_index(rows.size()) - before(rows, nodes[to_size(node)].stop);
            held += Offset{nodes[to_size(d)].columns()} * left;
        }
    }
    return held;
}

std::vector<bool> pending_in(const std::vector<Node> &nodes, const Fronts &fronts)
{
    std::vector<bool> pending;
    for (std::size_t s = 0; s < nodes.size(); ++s)
    {
        const Offset below = nodes[s].contribution();
        pending.push_back(held_by(nodes, fronts, to_index(s)) <= below * (below + 1) / 2);
        for (std::size_t c = 0; c < s; ++c)
        {
            if (nodes[c].parent == to_index(s) && !pending[c])
            {
                pending[s] = false;
            }
        }
    }
    return pending;
}

void follow(const std::vector<Node> &nodes, const Fronts &fronts, Index node, Expected &expected)
{
    const std::span<const Index> rows = fronts.rows(node);
    Index at = node;
    while (expected.pending[to_size(at)] && nodes[to_size(at)].parent != kRoot)
    {
        const Index from = before(rows, nodes[to_size(at)].stop);
        at = nodes[to_size(at)].parent;
        const bool last = !expected.pending[to_size(at)];
        const Index to = last ? to_index(rows.size()) : before(rows, nodes[to_size(at)].stop);
        if (to > from)
        {
            expected.sources[to_size(at)].push_back({node, from, to});
        }
    }
}

Expected expected_in(const std::vector<Node> &nodes, const Fronts &fronts)
{
    Expected expected{.pending = pending_in(nodes, fronts),
                      .sources = std::vector<List>(nodes.size())};
    for (Index node = 0; node < to_index(nodes.size()); ++node)
    {
        follow(nodes, fronts, node, expected);
    }
    return expected;
}

List listed(std::span<const Source> sources)
{
    List list;
    for (const Source &source : sources)
    {
        list.push_back({source.node, source.from, source.to});
    }
    return list;
}

Offset read_by(const std::vector<Node> &nodes, std::span<const Source> sources)
{
    Offset read = 0;
    for (const Source &source : sources)
    {
        const Node &node = nodes[to_size(source.node)];
        read += Offset{node.columns()} * (node.front - source.from);
    }
    return read;
}

std::vector<Offset> blocks_in(const std::vector<Node> &nodes)
{
    std::vector<Offset> blocks(nodes.size(), 0);
    for (const Node &node : nodes)
    {
        if (node.parent != kRoot)
        {
            const Offset below = node.contribution();
            blocks[to_size(node.parent)] += below * (below + 1) / 2;
        }
    }
    return blocks;
}

class SourceTest : public testing::Test
{
  protected:
    void expect_postponed(const Tree &tree)
    {
        std::vector<Node> nodes = tree.nodes;
        const Sources sources = postpone(nodes, tree.fronts);
        const Expected expected = expected_in(nodes, tree.fronts);
        const std::vector<Offset> blocks = blocks_in(nodes);
        for (std::size_t s = 0; s < nodes.size(); ++s)
        {
            SCOPED_TRACE(s);
            const std::span<const Source> applied = sources.of(to_index(s));
            EXPECT_EQ(nodes[s].pending, expected.pending[s]);
            EXPECT_EQ(listed(applied), expected.sources[s]);
            EXPECT_LE(read_by(nodes, applied), blocks[s]);
            record(nodes, to_index(s), applied);
        }
    }

    Seen seen_;

  private:
    void record(const std::vector<Node> &nodes, Index node, std::span<const Source> applied)
    {
        const bool pending = nodes[to_size(node)].pending;
        const auto grown = [&](const Source &source)
        { return source.from > nodes[to_size(source.node)].columns(); };
        seen_.pending += pending ? 1 : 0;
        seen_.leaves += pending && applied.empty() ? 1 : 0;
        seen_.chained += pending && !applied.empty() ? 1 : 0;
        seen_.split += std::ranges::any_of(applied, grown) ? 1 : 0;
        seen_.settled += !pending && !applied.empty() ? 1 : 0;
    }
};

TEST_F(SourceTest, Exact)
{
    for (const Case &item : cases())
    {
        for (const Costs &costs : kCosts)
        {
            SCOPED_TRACE(item.name + " " + std::to_string(costs.front));
            expect_postponed(analysed(item, costs));
        }
    }
    EXPECT_GT(seen_.pending, 0);
    EXPECT_GT(seen_.leaves, 0);
    EXPECT_GT(seen_.chained, 0);
    EXPECT_GT(seen_.split, 0);
    EXPECT_GT(seen_.settled, 0);
}

TEST_F(SourceTest, Replaced)
{
    EXPECT_TRUE(replaces(0, 0));
    EXPECT_FALSE(replaces(1, 0));
    EXPECT_TRUE(replaces(10, 4));
    EXPECT_FALSE(replaces(11, 4));
}

TEST_F(SourceTest, Empty)
{
    std::vector<Node> nodes;
    postpone(nodes, analysed(cases().front(), kUnmerged).fronts);
    EXPECT_TRUE(nodes.empty());
}

}
