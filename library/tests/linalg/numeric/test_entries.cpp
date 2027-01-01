#include "linalg/numeric/entries.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/merge.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/costs.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Offset;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::linalg::Pattern;
using biyos::linalg::numeric::Entries;
using biyos::linalg::numeric::Entry;
using biyos::linalg::symbolic::Costs;
using biyos::linalg::symbolic::Settings;
using biyos::linalg::symbolic::Tree;
using biyos::test::amd_of;
using biyos::test::Case;
using biyos::test::cases;
using biyos::test::kCosts;

struct Pair
{
    Index row;
    Index column;
};

std::vector<Pair> originals_of(const Pattern &pattern)
{
    std::vector<Pair> pairs;
    for (Index j = 0; j < pattern.size(); ++j)
    {
        for (Offset p = pattern.starts()[to_size(j)]; p < pattern.starts()[to_size(j) + 1]; ++p)
        {
            pairs.push_back({.row = pattern.rows()[to_size(p)], .column = j});
        }
    }
    return pairs;
}

Pair placed_of(const Tree &tree, Index node, const Entry &entry)
{
    const std::span<const Index> rows = tree.fronts.rows(node);
    const std::span<const Index> order = tree.permutation.order();
    const Index row = order[to_size(rows[to_size(entry.row)])];
    const Index column = order[to_size(rows[to_size(entry.column)])];
    return {.row = (std::max)(row, column), .column = (std::min)(row, column)};
}

void expect_placed(const Pattern &pattern, const Tree &tree)
{
    const Entries entries(pattern, tree);
    const std::vector<Pair> originals = originals_of(pattern);
    std::vector<int> seen(originals.size(), 0);
    for (Index node = 0; node < static_cast<Index>(tree.nodes.size()); ++node)
    {
        Offset last = -1;
        for (const Entry &entry : entries.of(node))
        {
            const Pair want = originals[to_size(entry.source)];
            const Pair have = placed_of(tree, node, entry);
            EXPECT_EQ(have.row, (std::max)(want.row, want.column));
            EXPECT_EQ(have.column, (std::min)(want.row, want.column));
            EXPECT_LT(entry.column, tree.nodes[to_size(node)].columns());
            EXPECT_GE(entry.row, entry.column);
            EXPECT_GT(entry.source, last);
            last = entry.source;
            ++seen[to_size(entry.source)];
        }
    }
    EXPECT_TRUE(std::ranges::all_of(seen, [](int count) { return count == 1; }));
}

Tree analysed(const Pattern &pattern, const biyos::linalg::Permutation &order, const Costs &costs)
{
    Env env;
    TimingTree timing;
    return biyos::linalg::symbolic::analyse(pattern,
                                            order,
                                            Settings{.costs = costs},
                                            Timing{env.stream(), timing});
}

}

TEST(EntriesTest, Placed)
{
    for (const Case &item : cases())
    {
        for (const Costs &costs : kCosts)
        {
            SCOPED_TRACE(item.name);
            expect_placed(item.pattern, analysed(item.pattern, item.permutation, costs));
            expect_placed(item.pattern, analysed(item.pattern, amd_of(item.pattern), costs));
        }
    }
}

TEST(EntriesTest, Empty)
{
    const Pattern pattern(0, {0}, {});
    const Tree tree = analysed(pattern, biyos::linalg::Permutation({}), {});
    EXPECT_TRUE(tree.nodes.empty());
    expect_placed(pattern, tree);
}
