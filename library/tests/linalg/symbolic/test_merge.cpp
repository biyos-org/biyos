#include "linalg/symbolic/merge.hpp"

#include "core/numbers.hpp"
#include "graphs.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/columns/counts.hpp"
#include "linalg/symbolic/flops.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/statistics.hpp"
#include "linalg/symbolic/supernodes.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/costs.hpp"
#include "symbolic/exact.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <numeric>
#include <utility>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::Pattern;
using biyos::linalg::Permutation;
using biyos::linalg::symbolic::assembly_of;
using biyos::linalg::symbolic::Costs;
using biyos::linalg::symbolic::Counts;
using biyos::linalg::symbolic::extra_of;
using biyos::linalg::symbolic::flops_of;
using biyos::linalg::symbolic::fundamental;
using biyos::linalg::symbolic::Grown;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::Load;
using biyos::linalg::symbolic::load_of;
using biyos::linalg::symbolic::merged;
using biyos::linalg::symbolic::Node;
using biyos::linalg::symbolic::Statistics;
using biyos::linalg::symbolic::statistics_of;
using biyos::linalg::symbolic::Supernodes;
using biyos::test::arrow;
using biyos::test::Case;
using biyos::test::cases;
using biyos::test::Exact;
using biyos::test::exact_of;
using biyos::test::kCosts;
using biyos::test::kUnmerged;
using biyos::test::Link;
using biyos::test::linked;
using biyos::test::natural_of;
using biyos::test::postordered;

constexpr Offset kFill = 1000000;
constexpr Offset kEndless = (std::numeric_limits<Offset>::max)();
constexpr Costs kSummed{.front = 10, .block = 1, .addition = 1, .fill = 3, .solve = 2};
constexpr Node kSingle{.start = 0, .stop = 1, .front = 4, .parent = kRoot, .pending = true};
constexpr Node kPair{.start = 0, .stop = 2, .front = 5, .parent = kRoot, .pending = true};
constexpr Offset kSum = 6;

struct Analysed
{
    Supernodes supernodes;
    Counts counts;
};

Analysed analysed(const Pattern &pattern, const Permutation &permutation)
{
    Exact exact = exact_of(pattern, permutation);
    Supernodes supernodes = fundamental(exact.parent, exact.columns);
    return {.supernodes = std::move(supernodes),
            .counts = {.rows = std::move(exact.rows), .columns = std::move(exact.columns)}};
}

Offset unsummed(const Grown &grown)
{
    const Node node{.start = 0, .stop = grown.columns, .front = grown.front, .parent = kRoot};
    return load_of(node, kSummed).factor;
}

std::vector<Index> identity_of(Index size)
{
    std::vector<Index> identity(to_size(size));
    std::iota(identity.begin(), identity.end(), Index{0});
    return identity;
}

Permutation reversed_of(Index size)
{
    std::vector<Index> order = identity_of(size);
    std::ranges::reverse(order);
    return Permutation(std::move(order));
}

std::vector<Index> sizes_of(const Supernodes &supernodes, const std::vector<Index> &owner)
{
    std::vector<Index> sizes(owner.size(), 0);
    for (Index s = 0; s < supernodes.size(); ++s)
    {
        sizes[to_size(owner[to_size(s)])] += supernodes.columns(s);
    }
    return sizes;
}

Statistics measured(const Analysed &item, const std::vector<Index> &owner)
{
    const std::vector<Node> nodes = assembly_of(item.supernodes, owner).nodes;
    return statistics_of(nodes, item.counts.columns, 0);
}

Offset extras_of(const Supernodes &supernodes, const std::vector<Index> &owner)
{
    Offset extras = 0;
    std::vector<Index> columns(owner.size(), 0);
    for (Index s = 0; s < supernodes.size(); ++s)
    {
        columns[to_size(s)] += supernodes.columns(s);
        const Index p = supernodes.parent[to_size(s)];
        if (owner[to_size(s)] == s)
        {
            continue;
        }
        const Index below = supernodes.fronts[to_size(s)] - supernodes.columns(s);
        const Index joined = columns[to_size(s)];
        const Index rows = supernodes.fronts[to_size(p)] + columns[to_size(p)] + joined;
        extras += extra_of(joined, joined + below, rows);
        columns[to_size(p)] += joined;
    }
    return extras;
}

void expect_grouped(const Supernodes &supernodes, const std::vector<Index> &owner)
{
    for (Index s = 0; s < supernodes.size(); ++s)
    {
        const Index top = owner[to_size(s)];
        EXPECT_EQ(owner[to_size(top)], top);
        if (top != s)
        {
            const Index p = supernodes.parent[to_size(s)];
            ASSERT_NE(p, kRoot);
            EXPECT_EQ(owner[to_size(p)], top);
        }
    }
}

Pattern chain(Index size)
{
    std::vector<Link> links;
    for (Index j = 0; j + 1 < size; ++j)
    {
        links.push_back({.row = j + 1, .column = j});
    }
    return linked(size, links);
}

Index best_size(Offset front, Index most)
{
    Index best = 1;
    Offset added = 0;
    Offset least = front;
    for (Index size = 2; size <= most; ++size)
    {
        const Index joined = size - 1;
        added += extra_of(joined, joined + 1, size + 1) + kFill * joined;
        if ((front + added) * best < least * size)
        {
            least = front + added;
            best = size;
        }
    }
    return best;
}

struct Clique
{
    Index columns;
    Index below;
};

void tie(std::vector<Link> &links, Index from, Index columns, Index below, Index hub)
{
    for (Index j = from; j < from + columns; ++j)
    {
        for (Index i = j + 1; i < from + columns; ++i)
        {
            links.push_back({.row = i, .column = j});
        }
        for (Index i = hub; i < hub + below; ++i)
        {
            links.push_back({.row = i, .column = j});
        }
    }
}

Analysed hung(const std::vector<Clique> &cliques, Index size)
{
    Index hub = 0;
    for (const Clique &clique : cliques)
    {
        hub += clique.columns;
    }
    std::vector<Link> links;
    Index from = 0;
    for (const Clique &clique : cliques)
    {
        tie(links, from, clique.columns, clique.below, hub);
        from += clique.columns;
    }
    tie(links, hub, size, 0, hub);
    return analysed(linked(hub + size, links), natural_of(hub + size));
}

struct Tower
{
    Index leaves;
    Index reach;
    std::vector<Clique> cliques;
    Index size;
};

Analysed built(const Tower &tower)
{
    std::vector<Link> links;
    for (Index leaf = 0; leaf < tower.leaves; ++leaf)
    {
        tie(links, leaf, 1, tower.reach, tower.leaves);
    }
    Index from = tower.leaves;
    for (const Clique &clique : tower.cliques)
    {
        const Index next = from + clique.columns;
        tie(links, from, clique.columns, clique.below, next);
        from = next;
    }
    tie(links, from, tower.size, 0, from);
    const Index order = from + tower.size;
    return analysed(linked(order, links), natural_of(order));
}

Analysed crowded(Index reach)
{
    return built({.leaves = 4, .reach = reach, .cliques = {{.columns = 1, .below = 2}}, .size = 3});
}

std::vector<Index> merged(const Analysed &item, const Costs &costs)
{
    return merged(item.supernodes, item.counts, costs);
}

Index joined_to(const std::vector<Index> &owner, Index top)
{
    const auto joined = static_cast<std::size_t>(std::ranges::count(owner, top));
    return to_index(joined) - 1;
}

}

TEST(MergeTest, Unmerged)
{
    for (const Case &item : cases())
    {
        const Analysed result = analysed(item.pattern, postordered(item));
        EXPECT_EQ(merged(result, kUnmerged), identity_of(result.supernodes.size())) << item.name;
    }
}

TEST(MergeTest, Grouped)
{
    for (const Case &item : cases())
    {
        SCOPED_TRACE(item.name);
        const Analysed result = analysed(item.pattern, postordered(item));
        for (const Costs &costs : kCosts)
        {
            expect_grouped(result.supernodes, merged(result, costs));
        }
    }
}

TEST(MergeTest, Flops)
{
    for (const Case &item : cases())
    {
        SCOPED_TRACE(item.name);
        const Analysed result = analysed(item.pattern, postordered(item));
        const Offset exact = measured(result, identity_of(result.supernodes.size())).flops;
        for (const Costs &costs : kCosts)
        {
            const std::vector<Index> owner = merged(result, costs);
            const Offset extras = extras_of(result.supernodes, owner);
            EXPECT_EQ(measured(result, owner).flops, exact + extras);
        }
    }
}

TEST(MergeTest, Cheaper)
{
    constexpr Costs kPlain{.front = 300, .block = 0, .addition = 0, .fill = 3};
    const auto priced = [&](const Statistics &tree)
    { return tree.flops + kPlain.front * tree.supernodes + kPlain.fill * tree.stored; };
    for (const Case &item : cases())
    {
        const Analysed result = analysed(item.pattern, postordered(item));
        const Statistics exact = measured(result, identity_of(result.supernodes.size()));
        const Statistics after = measured(result, merged(result, kPlain));
        EXPECT_LE(priced(after), priced(exact)) << item.name;
    }
}

TEST(MergeTest, Chain)
{
    constexpr Index kSize = 101;
    constexpr Costs kSteady{.front = 50 * kFill, .block = 0, .addition = 0, .fill = kFill};
    const Analysed result = analysed(chain(kSize), natural_of(kSize));
    const std::vector<Index> owner = merged(result, kSteady);
    const std::vector<Index> sizes = sizes_of(result.supernodes, owner);
    const Index best = best_size(kSteady.front, kSize);
    for (Index s = 0; s + 1 < result.supernodes.size(); ++s)
    {
        if (owner[to_size(s)] == s)
        {
            EXPECT_EQ(sizes[to_size(s)], best);
        }
    }
    EXPECT_EQ(best, 10);
}

TEST(MergeTest, Star)
{
    constexpr Index kSize = 250;
    constexpr Costs kSteady{.front = 20 * kFill, .block = 0, .addition = 0, .fill = kFill};
    const Analysed result = analysed(arrow(kSize), reversed_of(kSize));
    EXPECT_EQ(joined_to(merged(result, kSteady), kSize - 1), 20);
}

TEST(MergeTest, Carried)
{
    constexpr Index kLeaves = 250;
    constexpr Index kHub = kLeaves;
    constexpr Index kTop = kLeaves + 2;
    constexpr Costs kSteady{.front = 20 * kFill, .block = 0, .addition = 0, .fill = kFill};
    std::vector<Link> links{{.row = kTop, .column = kHub}, {.row = kTop, .column = kHub + 1}};
    for (Index leaf = 0; leaf < kLeaves; ++leaf)
    {
        links.push_back({.row = kHub, .column = leaf});
    }
    const Analysed result = analysed(linked(kTop + 1, links), natural_of(kTop + 1));
    const std::vector<Index> owner = merged(result, kSteady);
    EXPECT_EQ(owner[to_size(kHub)], kTop);
    EXPECT_EQ(owner[to_size(kHub + 1)], kHub + 1);
    EXPECT_EQ(joined_to(owner, kTop), 20);
}

TEST(MergeTest, Largest)
{
    const Analysed result = hung({{.columns = 1, .below = 3}, {.columns = 1, .below = 5}}, 6);
    const Costs costs{.front = 34, .block = 0, .addition = 0, .fill = 0};
    EXPECT_EQ(merged(result, costs), (std::vector<Index>{0, 2, 2}));
}

TEST(MergeTest, Pending)
{
    const Analysed result = hung({{.columns = 1, .below = 4}}, 5);
    const Costs blocks{.front = 0, .block = 2, .addition = 0, .fill = 0};
    const Costs additions{.front = 0, .block = 0, .addition = 2, .fill = 0};
    EXPECT_EQ(merged(result, blocks), (std::vector<Index>{0, 1}));
    EXPECT_EQ(merged(result, additions), (std::vector<Index>{1, 1}));
}

TEST(MergeTest, Block)
{
    const Analysed result = hung({{.columns = 5, .below = 4}}, 5);
    const Costs blocks{.front = 0, .block = 8, .addition = 0, .fill = 0};
    const Costs additions{.front = 0, .block = 0, .addition = 8, .fill = 0};
    EXPECT_EQ(merged(result, blocks), (std::vector<Index>{1, 1}));
    EXPECT_EQ(merged(result, additions), (std::vector<Index>{0, 1}));
}

TEST(MergeTest, Triangle)
{
    const Analysed result = hung({{.columns = 1, .below = 4}}, 5);
    const Costs additions{.front = 0, .block = 0, .addition = 1, .fill = 0};
    EXPECT_EQ(merged(result, additions), (std::vector<Index>{0, 1}));
}

TEST(MergeTest, Settled)
{
    const Analysed result = built({.leaves = 0,
                                   .reach = 0,
                                   .cliques = {{.columns = 5, .below = 4},
                                               {.columns = 1, .below = 10},
                                               {.columns = 1, .below = 12}},
                                   .size = 13});
    const Costs blocks{.front = 0, .block = 2, .addition = 0, .fill = 0};
    EXPECT_EQ(merged(result, blocks), (std::vector<Index>{0, 3, 3, 3}));
}

TEST(MergeTest, Absorbed)
{
    const Analysed result =
        built({.leaves = 0,
               .reach = 0,
               .cliques = {{.columns = 2, .below = 1}, {.columns = 1, .below = 5}},
               .size = 12});
    const Costs blocks{.front = 0, .block = 101, .addition = 0, .fill = 0};
    EXPECT_EQ(merged(result, blocks), (std::vector<Index>{1, 1, 2}));
}

TEST(MergeTest, Held)
{
    const Costs blocks{.front = 0, .block = 3, .addition = 0, .fill = 0};
    EXPECT_EQ(merged(crowded(2), blocks), (std::vector<Index>{0, 1, 2, 3, 5, 5}));
    EXPECT_EQ(merged(crowded(1), blocks), identity_of(6));
}

TEST(MergeTest, Inherited)
{
    const Analysed result =
        built({.leaves = 4,
               .reach = 4,
               .cliques = {{.columns = 1, .below = 3}, {.columns = 1, .below = 3}},
               .size = 4});
    const Costs blocks{.front = 0, .block = 5, .addition = 0, .fill = 0};
    EXPECT_EQ(merged(result, blocks), (std::vector<Index>{0, 1, 2, 3, 6, 6, 6}));
}

TEST(MergeTest, Padded)
{
    constexpr Index kSize = 9;
    const Costs costs{.front = 10, .block = 10, .addition = 0, .fill = 0};
    const Analysed result = analysed(chain(kSize), natural_of(kSize));
    EXPECT_EQ(merged(result, costs), (std::vector<Index>{2, 2, 2, 5, 5, 5, 7, 7}));
}

TEST(MergeTest, Bounded)
{
    constexpr Index kSize = 100;
    const Analysed result = analysed(arrow(kSize), reversed_of(kSize));
    const Costs costs{.front = kEndless, .block = 0, .addition = 0, .fill = 0};
    EXPECT_EQ(joined_to(merged(result, costs), kSize - 1), 13);
}

TEST(MergeTest, Factor)
{
    Node node{.start = 3, .stop = 5, .front = 5, .parent = kRoot};
    const Offset flops = flops_of(node);
    EXPECT_EQ(load_of(node, kUnmerged).factor, flops);
    const Costs costs{.front = 1000, .block = 7, .addition = 2, .fill = 100};
    const Offset entries = 9;
    const Offset below = 6;
    const Offset blocked = load_of(node, costs).factor;
    EXPECT_EQ(blocked, flops + 1000 + 100 * entries + 7 * below);
    node.pending = true;
    const Offset summed = load_of(node, costs).factor;
    EXPECT_EQ(summed, flops + 1000 + 100 * entries + 2 * 2 * below);
    const Node single{.start = 4, .stop = 5, .front = 4, .parent = kRoot, .pending = true};
    const Offset once = flops_of(single) + 1000 + 100 * 4 + 2 * below;
    EXPECT_EQ(load_of(single, costs).factor, once);
}

TEST(MergeTest, Opened)
{
    const Grown opened{.columns = 3, .front = 6, .closed = false};
    EXPECT_EQ(load_of(kSingle, opened, kSummed).factor, unsummed(opened));
    EXPECT_EQ(load_of(kPair, opened, kSummed).factor, unsummed(opened) + kSum);
}

TEST(MergeTest, Closed)
{
    for (const Index columns : {0, 1, 2})
    {
        const Grown closed{.columns = columns, .front = 6, .closed = true};
        const Offset sum = columns > 1 ? kSum : 0;
        EXPECT_EQ(load_of(kSingle, closed, kSummed).factor, unsummed(closed) + sum);
        EXPECT_EQ(load_of(kPair, closed, kSummed).factor, unsummed(closed) + kSum);
    }
}

TEST(MergeTest, Side)
{
    const Costs costs{.front = 1000, .block = 7, .addition = 2, .fill = 100, .solve = 3};
    const Offset entries = 9;
    const Node node{.start = 3, .stop = 5, .front = 5, .parent = kRoot};
    EXPECT_EQ(load_of(node, costs).side, 2 * (2 * 5 + 3 * entries));
    EXPECT_EQ(load_of(node, kUnmerged).side, 0);
}

TEST(MergeTest, Load)
{
    const Costs costs{};
    const Node node{.start = 3, .stop = 5, .front = 5, .parent = kRoot};
    const Load one = load_of(node, costs);
    const Load two = load_of(std::vector<Node>{node, node}, costs);
    EXPECT_EQ(two.factor, 2 * one.factor);
    EXPECT_EQ(two.side, 2 * one.side);
    EXPECT_EQ(two.total(0), two.factor);
    EXPECT_EQ(two.total(3), two.factor + 3 * two.side);
}

TEST(MergeTest, Empty)
{
    const Supernodes supernodes = fundamental(std::vector<Index>{}, std::vector<Index>{});
    EXPECT_TRUE(merged(supernodes, Counts{}, Costs{}).empty());
}
