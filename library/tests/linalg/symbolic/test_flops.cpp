#include "linalg/symbolic/flops.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/merge.hpp"
#include "linalg/symbolic/sources.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/costs.hpp"

#include <gtest/gtest.h>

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
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::symbolic::analyse;
using biyos::linalg::symbolic::Costs;
using biyos::linalg::symbolic::extra_of;
using biyos::linalg::symbolic::flops_of;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::Node;
using biyos::linalg::symbolic::postpone;
using biyos::linalg::symbolic::Source;
using biyos::linalg::symbolic::Sources;
using biyos::linalg::symbolic::Tree;
using biyos::test::Case;
using biyos::test::cases;
using biyos::test::kCosts;

Offset updated(Index front, Index from, Index to)
{
    Offset flops = 0;
    for (Index column = from; column < to; ++column)
    {
        flops += Offset{2} * (front - column);
    }
    return flops;
}

Offset flops_at(const std::vector<Node> &nodes, const Sources &sources, Index node)
{
    const Node &at = nodes[to_size(node)];
    const Index opened = at.pending ? at.columns() : at.front;
    Offset flops = 0;
    for (Index k = 0; k < at.columns(); ++k)
    {
        flops += at.front - k - 1 + updated(at.front, k + 1, opened);
    }
    for (const Source &source : sources.of(node))
    {
        const Node &from = nodes[to_size(source.node)];
        flops += from.columns() * updated(from.front, source.from, source.to);
    }
    return flops;
}

void expect_flops(const Tree &tree)
{
    std::vector<Node> nodes = tree.nodes;
    const Sources sources = postpone(nodes, tree.fronts);
    const std::vector<Offset> flops = flops_of(nodes, sources);
    ASSERT_EQ(flops.size(), nodes.size());
    for (std::size_t s = 0; s < nodes.size(); ++s)
    {
        EXPECT_EQ(flops[s], flops_at(nodes, sources, to_index(s))) << s;
    }
    EXPECT_EQ(std::accumulate(flops.begin(), flops.end(), Offset{0}), tree.statistics.flops);
}

TEST(FlopTest, Exact)
{
    Env env;
    TimingTree timings;
    for (const Case &item : cases())
    {
        for (const Costs &costs : kCosts)
        {
            SCOPED_TRACE(item.name + " " + std::to_string(costs.front));
            expect_flops(
                analyse(item.pattern, item.permutation, {.costs = costs}, {env.stream(), timings}));
        }
    }
}

TEST(FlopTest, Extra)
{
    for (const Index front : {5, 9, 30})
    {
        for (const Index rows : {front, front + 1, front + 17})
        {
            const Node before{.start = 0, .stop = 4, .front = front, .parent = kRoot};
            const Node after{.start = 0, .stop = 4, .front = rows, .parent = kRoot};
            EXPECT_EQ(extra_of(4, front, rows), flops_of(after) - flops_of(before));
        }
    }
}

TEST(FlopTest, Saturated)
{
    constexpr Index kLargest = (std::numeric_limits<Index>::max)();
    constexpr Offset kMost = (std::numeric_limits<Offset>::max)();
    const std::vector<Node> nodes{{.start = 0, .stop = 9, .front = kLargest, .parent = 1},
                                  {.start = 9, .stop = 10, .front = 1, .parent = kRoot}};
    const Sources sources({0, 0, 1}, {{.node = 0, .from = 9, .to = kLargest}});
    EXPECT_EQ(flops_of(nodes, sources), (std::vector<Offset>{kMost, kMost}));
    EXPECT_EQ(extra_of(kLargest / 2, kLargest / 2, kLargest), kMost);
}

}
