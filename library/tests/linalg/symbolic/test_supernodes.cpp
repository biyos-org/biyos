#include "linalg/symbolic/supernodes.hpp"

#include "core/numbers.hpp"
#include "graphs.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/forest.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/exact.hpp"

#include <gtest/gtest.h>

#include <numeric>
#include <utility>
#include <vector>

namespace
{

using biyos::Index;
using biyos::to_size;
using biyos::linalg::Permutation;
using biyos::linalg::symbolic::amalgamated;
using biyos::linalg::symbolic::fundamental;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::Supernodes;
using biyos::test::arrow;
using biyos::test::Case;
using biyos::test::cases;
using biyos::test::Exact;
using biyos::test::exact_of;
using biyos::test::fundamental_of;
using biyos::test::postordered;

constexpr Index kNemins[] = {1, 2, 4, 16};

struct Analysed
{
    Exact exact;
    Supernodes supernodes;
};

Analysed analysed(const Case &item)
{
    Exact exact = exact_of(item.pattern, postordered(item));
    Supernodes supernodes = fundamental(exact.parent, exact.columns);
    return {.exact = std::move(exact), .supernodes = std::move(supernodes)};
}

std::vector<Index> owners_of(const Supernodes &supernodes, Index size)
{
    std::vector<Index> owner(to_size(size));
    for (Index s = 0; s < supernodes.size(); ++s)
    {
        for (Index j = supernodes.starts[to_size(s)]; j < supernodes.starts[to_size(s) + 1]; ++j)
        {
            owner[to_size(j)] = s;
        }
    }
    return owner;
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

void expect_grouped(const Supernodes &supernodes, const std::vector<Index> &owner, Index nemin)
{
    const std::vector<Index> sizes = sizes_of(supernodes, owner);
    for (Index s = 0; s < supernodes.size(); ++s)
    {
        const Index top = owner[to_size(s)];
        const Index p = supernodes.parent[to_size(s)];
        EXPECT_EQ(owner[to_size(top)], top);
        if (top != s)
        {
            ASSERT_NE(p, kRoot);
            EXPECT_EQ(owner[to_size(p)], top);
            EXPECT_LE(sizes[to_size(top)], 2 * nemin - 2);
        }
        else if (p != kRoot)
        {
            const Index above = owner[to_size(p)];
            EXPECT_TRUE(sizes[to_size(s)] >= nemin || sizes[to_size(above)] >= nemin);
        }
    }
}

}

TEST(SupernodeTest, Fundamental)
{
    for (const Case &item : cases())
    {
        const Analysed result = analysed(item);
        EXPECT_EQ(result.supernodes.starts, fundamental_of(result.exact)) << item.name;
        for (Index s = 0; s < result.supernodes.size(); ++s)
        {
            const Index start = result.supernodes.starts[to_size(s)];
            EXPECT_EQ(result.supernodes.fronts[to_size(s)], result.exact.columns[to_size(start)])
                << item.name;
        }
    }
}

TEST(SupernodeTest, Parent)
{
    for (const Case &item : cases())
    {
        const Analysed result = analysed(item);
        const Supernodes &supernodes = result.supernodes;
        const std::vector<Index> owner = owners_of(supernodes, item.pattern.size());
        for (Index s = 0; s < supernodes.size(); ++s)
        {
            const Index last = supernodes.starts[to_size(s) + 1] - 1;
            const Index p = result.exact.parent[to_size(last)];
            EXPECT_EQ(supernodes.parent[to_size(s)], p == kRoot ? kRoot : owner[to_size(p)])
                << item.name;
        }
    }
}

TEST(SupernodeTest, Empty)
{
    const Supernodes supernodes = fundamental(std::vector<Index>{}, std::vector<Index>{});
    EXPECT_EQ(supernodes.starts, (std::vector<Index>{0}));
    EXPECT_EQ(supernodes.size(), 0);
    EXPECT_TRUE(amalgamated(supernodes, 4).empty());
}

TEST(SupernodeTest, Single)
{
    for (const Case &item : cases())
    {
        const Analysed result = analysed(item);
        std::vector<Index> identity(to_size(result.supernodes.size()));
        std::iota(identity.begin(), identity.end(), Index{0});
        EXPECT_EQ(amalgamated(result.supernodes, 1), identity) << item.name;
    }
}

TEST(SupernodeTest, Amalgamated)
{
    for (const Case &item : cases())
    {
        const Analysed result = analysed(item);
        for (const Index nemin : kNemins)
        {
            SCOPED_TRACE(item.name);
            expect_grouped(result.supernodes, amalgamated(result.supernodes, nemin), nemin);
        }
    }
}

TEST(SupernodeTest, Star)
{
    const Permutation reversed({6, 5, 4, 3, 2, 1, 0});
    const Exact exact = exact_of(arrow(7), reversed);
    const Supernodes supernodes = fundamental(exact.parent, exact.columns);
    EXPECT_EQ(supernodes.starts, (std::vector<Index>{0, 1, 2, 3, 4, 5, 6, 7}));
    EXPECT_EQ(amalgamated(supernodes, 4), (std::vector<Index>{6, 6, 6, 3, 4, 5, 6}));
}

TEST(SupernodeTest, Unordered)
{
    const std::vector<Index> parent{2, 3, 3, kRoot};
    const std::vector<Index> counts{2, 3, 2, 1};
    EXPECT_EQ(fundamental(parent, counts).starts, (std::vector<Index>{0, 1, 2, 3, 4}));
}
