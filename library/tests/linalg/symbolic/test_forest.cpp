#include "linalg/symbolic/forest.hpp"

#include "core/numbers.hpp"
#include "draws.hpp"
#include "held.hpp"
#include "linalg/sparse/permutation.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <span>
#include <vector>

namespace
{

using biyos::Index;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::Permutation;
using biyos::linalg::symbolic::Children;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::postorder;
using biyos::linalg::symbolic::relabelled;
using biyos::test::below;
using biyos::test::Engine;
using biyos::test::held;
using biyos::test::shuffled;

std::vector<Index> forest(std::uint64_t seed, Index size)
{
    Engine engine(seed);
    const std::vector<Index> labels = shuffled(engine, size);
    std::vector<Index> parent(to_size(size), kRoot);
    for (Index j = 0; j + 1 < size; ++j)
    {
        const Index above = j + 1 + below(engine, size - j);
        if (above < size)
        {
            parent[to_size(labels[to_size(j)])] = labels[to_size(above)];
        }
    }
    return parent;
}

std::vector<Index> identity(Index size)
{
    std::vector<Index> order(to_size(size));
    std::iota(order.begin(), order.end(), Index{0});
    return order;
}

bool descends(std::span<const Index> parent, Index node, Index top)
{
    while (node != kRoot && node != top)
    {
        node = parent[to_size(node)];
    }
    return node == top;
}

void expect_contiguous(std::span<const Index> parent, const Permutation &order)
{
    const std::span<const Index> ranks = order.inverse();
    const Index size = to_index(parent.size());
    for (Index top = 0; top < size; ++top)
    {
        Index low = size;
        Index count = 0;
        for (Index node = 0; node < size; ++node)
        {
            if (descends(parent, node, top))
            {
                low = (std::min)(low, ranks[to_size(node)]);
                ++count;
            }
        }
        EXPECT_EQ(ranks[to_size(top)] - low + 1, count);
    }
}

}

TEST(ForestTest, Children)
{
    const std::vector<Index> parent{2, 2, kRoot, 4, kRoot, 2};
    const Children children(parent);
    EXPECT_EQ(children.size(), 6);
    EXPECT_EQ(held(children.of(2)), (std::vector<Index>{0, 1, 5}));
    EXPECT_EQ(held(children.of(4)), (std::vector<Index>{3}));
    EXPECT_TRUE(children.of(0).empty());
    EXPECT_EQ(held(children.roots()), (std::vector<Index>{2, 4}));
}

TEST(ForestTest, Empty)
{
    const Children children(std::vector<Index>{});
    EXPECT_EQ(children.size(), 0);
    EXPECT_TRUE(children.roots().empty());
    EXPECT_TRUE(postorder(children).empty());
}

TEST(ForestTest, Postorder)
{
    const std::vector<Index> parent{2, 2, kRoot, 4, kRoot, 2};
    EXPECT_EQ(postorder(Children(parent)), (std::vector<Index>{0, 1, 5, 2, 3, 4}));
}

TEST(ForestTest, Contiguous)
{
    for (std::uint64_t seed = 1; seed <= 20; ++seed)
    {
        const std::vector<Index> parent = forest(seed, to_index(seed) * 3);
        const std::vector<Index> order = postorder(Children(parent));
        std::vector<Index> sorted = order;
        std::ranges::sort(sorted);
        EXPECT_EQ(sorted, identity(to_index(parent.size())));
        expect_contiguous(parent, Permutation(order));
    }
}

TEST(ForestTest, Relabelled)
{
    for (std::uint64_t seed = 1; seed <= 20; ++seed)
    {
        const std::vector<Index> parent = forest(seed, to_index(seed) * 3);
        const std::vector<Index> order = postorder(Children(parent));
        const std::vector<Index> moved = relabelled(parent, Permutation(order));
        for (std::size_t k = 0; k < order.size(); ++k)
        {
            const Index p = parent[to_size(order[k])];
            EXPECT_EQ(moved[k] == kRoot ? kRoot : order[to_size(moved[k])], p);
            EXPECT_TRUE(moved[k] == kRoot || moved[k] > to_index(k));
        }
    }
}
