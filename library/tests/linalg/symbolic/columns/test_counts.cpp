#include "linalg/symbolic/columns/counts.hpp"

#include "core/numbers.hpp"
#include "graphs.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/columns/adjacency.hpp"
#include "linalg/symbolic/forest.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/exact.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::linalg::Permutation;
using biyos::linalg::symbolic::Adjacency;
using biyos::linalg::symbolic::Counts;
using biyos::linalg::symbolic::counts_of;
using biyos::linalg::symbolic::kRoot;
using biyos::test::arrow;
using biyos::test::Case;
using biyos::test::cases;
using biyos::test::entries_of;
using biyos::test::Exact;
using biyos::test::exact_of;
using biyos::test::filled;
using biyos::test::grid;
using biyos::test::natural_of;
using biyos::test::postordered;

Offset sum_of(const std::vector<Index> &counts)
{
    Offset sum = 0;
    for (const Index count : counts)
    {
        sum += count;
    }
    return sum;
}

}

TEST(CountTest, Exact)
{
    for (const Case &item : cases())
    {
        const Permutation permutation = postordered(item);
        const Exact exact = exact_of(item.pattern, permutation);
        const Counts counts =
            counts_of(Adjacency(item.pattern, permutation.inverse()), exact.parent);
        EXPECT_EQ(counts.rows, exact.rows) << item.name;
        EXPECT_EQ(counts.columns, exact.columns) << item.name;
    }
}

TEST(CountTest, Fill)
{
    for (const Case &item : cases())
    {
        const Permutation permutation = postordered(item);
        const Exact exact = exact_of(item.pattern, permutation);
        const Counts counts =
            counts_of(Adjacency(item.pattern, permutation.inverse()), exact.parent);
        EXPECT_EQ(sum_of(counts.columns), filled(item.pattern, item.permutation)) << item.name;
        EXPECT_EQ(sum_of(counts.rows), entries_of(exact)) << item.name;
    }
}

TEST(CountTest, Golden)
{
    const Counts arrowed =
        counts_of(Adjacency(arrow(4), natural_of(4).inverse()), std::vector<Index>{1, 2, 3, kRoot});
    EXPECT_EQ(arrowed.columns, (std::vector<Index>{4, 3, 2, 1}));
    EXPECT_EQ(arrowed.rows, (std::vector<Index>{1, 2, 3, 4}));
    const Permutation permutation = postordered({"grid", grid(3), natural_of(9)});
    const Exact exact = exact_of(grid(3), permutation);
    const Counts counts = counts_of(Adjacency(grid(3), permutation.inverse()), exact.parent);
    EXPECT_EQ(sum_of(counts.columns), Offset{29});
}
