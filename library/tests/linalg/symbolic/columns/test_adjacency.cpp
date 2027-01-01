#include "linalg/symbolic/columns/adjacency.hpp"

#include "core/numbers.hpp"
#include "held.hpp"
#include "linalg/sparse/pattern.hpp"
#include "symbolic/cases.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <set>
#include <span>
#include <vector>

namespace
{

using biyos::Index;
using biyos::to_size;
using biyos::linalg::Pattern;
using biyos::linalg::symbolic::Adjacency;
using biyos::test::Case;
using biyos::test::cases;
using biyos::test::held;

std::vector<std::set<Index>> neighbours_of(const Case &item)
{
    const Pattern &pattern = item.pattern;
    const std::span<const Index> inverse = item.permutation.inverse();
    std::vector<std::set<Index>> sets(to_size(pattern.size()));
    for (Index j = 0; j < pattern.size(); ++j)
    {
        for (const Index i : pattern.column(j))
        {
            if (i != j)
            {
                sets[to_size(inverse[to_size(i)])].insert(inverse[to_size(j)]);
                sets[to_size(inverse[to_size(j)])].insert(inverse[to_size(i)]);
            }
        }
    }
    return sets;
}

}

TEST(AdjacencyTest, Symmetric)
{
    for (const Case &item : cases())
    {
        const Adjacency graph(item.pattern, item.permutation.inverse());
        const std::vector<std::set<Index>> expected = neighbours_of(item);
        ASSERT_EQ(graph.size(), item.pattern.size()) << item.name;
        for (Index k = 0; k < graph.size(); ++k)
        {
            std::vector<Index> found = held(graph.neighbours(k));
            std::ranges::sort(found);
            const std::set<Index> &set = expected[to_size(k)];
            EXPECT_EQ(found, std::vector<Index>(set.begin(), set.end())) << item.name;
        }
    }
}
