#include "linalg/symbolic/supernodes.hpp"

#include "core/numbers.hpp"
#include "graphs.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/forest.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/exact.hpp"

#include <gtest/gtest.h>

#include <utility>
#include <vector>

namespace
{

using biyos::Index;
using biyos::to_size;
using biyos::linalg::Permutation;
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
}

TEST(SupernodeTest, Star)
{
    const Permutation reversed({6, 5, 4, 3, 2, 1, 0});
    const Exact exact = exact_of(arrow(7), reversed);
    const Supernodes supernodes = fundamental(exact.parent, exact.columns);
    EXPECT_EQ(supernodes.starts, (std::vector<Index>{0, 1, 2, 3, 4, 5, 6, 7}));
}

TEST(SupernodeTest, Unordered)
{
    const std::vector<Index> parent{2, 3, 3, kRoot};
    const std::vector<Index> counts{2, 3, 2, 1};
    EXPECT_EQ(fundamental(parent, counts).starts, (std::vector<Index>{0, 1, 2, 3, 4}));
}
