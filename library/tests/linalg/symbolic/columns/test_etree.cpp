#include "linalg/symbolic/columns/adjacency.hpp"
#include "linalg/symbolic/columns/etree.hpp"

#include "core/numbers.hpp"
#include "graphs.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/forest.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/exact.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Index;
using biyos::linalg::Permutation;
using biyos::linalg::symbolic::Adjacency;
using biyos::linalg::symbolic::elimination_tree;
using biyos::linalg::symbolic::kRoot;
using biyos::test::arrow;
using biyos::test::Case;
using biyos::test::cases;
using biyos::test::exact_of;
using biyos::test::natural_of;

}

TEST(EtreeTest, Exact)
{
    for (const Case &item : cases())
    {
        const Adjacency graph(item.pattern, item.permutation.inverse());
        EXPECT_EQ(elimination_tree(graph), exact_of(item.pattern, item.permutation).parent)
            << item.name;
    }
}

TEST(EtreeTest, Arrow)
{
    const Permutation reversed({3, 2, 1, 0});
    EXPECT_EQ(elimination_tree(Adjacency(arrow(4), natural_of(4).inverse())),
              (std::vector<Index>{1, 2, 3, kRoot}));
    EXPECT_EQ(elimination_tree(Adjacency(arrow(4), reversed.inverse())),
              (std::vector<Index>{3, 3, 3, kRoot}));
}
