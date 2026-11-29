#include "linalg/quotient/twins.hpp"

#include "core/numbers.hpp"
#include "graphs.hpp"
#include "linalg/quotient/graph.hpp"
#include "linalg/sparse/pattern.hpp"

#include <gtest/gtest.h>

#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::linalg::quotient::Graph;
using biyos::linalg::quotient::Merge;
using biyos::linalg::quotient::Twins;
using biyos::test::Link;
using biyos::test::linked;
using biyos::test::loaded;

using Pairs = std::vector<std::pair<Index, Index>>;

constexpr Index kSize = 6;
constexpr Offset kHash = 6;

Pairs found(const Graph &graph, const std::vector<Index> &nodes)
{
    Twins twins;
    twins.prepare(kSize);
    for (const Index node : nodes)
    {
        twins.add(node, kHash);
    }
    Pairs pairs;
    for (const Merge merge : twins.find(graph, nodes))
    {
        pairs.emplace_back(merge.into, merge.from);
    }
    return pairs;
}

}

TEST(TwinTest, Chain)
{
    const std::vector<Link> links{{4, 0}, {5, 1}, {4, 2}, {5, 3}};
    const Graph graph = loaded(linked(kSize, links), kSize);
    EXPECT_EQ(found(graph, {0, 1, 2, 3}), (Pairs{{3, 1}, {2, 0}}));
}

TEST(TwinTest, Split)
{
    const std::vector<Link> links{{4, 0}, {5, 0}, {4, 1}, {5, 1}};
    Graph graph = loaded(linked(kSize, links), kSize);
    EXPECT_EQ(found(graph, {0, 1}), (Pairs{{1, 0}}));
    graph.resize(1, 1, 2);
    EXPECT_EQ(found(graph, {0, 1}), Pairs{});
}
