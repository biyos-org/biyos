#include "linalg/symbolic/stack.hpp"

#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/symbolic/forest.hpp"
#include "symbolic/simulation.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::symbolic::arrange;
using biyos::linalg::symbolic::block_of;
using biyos::linalg::symbolic::Children;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::Sizes;
using biyos::test::below;
using biyos::test::Engine;
using biyos::test::simulated;

constexpr Index kWidest = 5;

struct Fronts
{
    std::vector<Index> parent;
    std::vector<Sizes> sizes;
};

Index adopter(const std::vector<Index> &children, Index from)
{
    for (Index k = from; k < to_index(children.size()); ++k)
    {
        if (children[to_size(k)] < kWidest)
        {
            return k;
        }
    }
    return kRoot;
}

Fronts drawn(std::uint64_t seed, Index size)
{
    Engine engine(seed);
    Fronts tree;
    std::vector<Index> children(to_size(size), 0);
    for (Index j = 0; j < size; ++j)
    {
        const Index reach = (std::min)(kWidest, size - 1 - j);
        const Index p = reach > 0 ? adopter(children, j + 1 + below(engine, reach)) : kRoot;
        if (p != kRoot)
        {
            ++children[to_size(p)];
        }
        const Index front = 1 + below(engine, 9);
        tree.parent.push_back(p);
        tree.sizes.push_back(
            {.front = front, .contribution = p == kRoot ? 0 : below(engine, front)});
    }
    return tree;
}

Offset sequenced(std::span<const Index> children,
                 std::span<const Offset> peaks,
                 std::span<const Sizes> sizes,
                 Offset front)
{
    Offset held = 0;
    Offset peak = 0;
    for (const Index c : children)
    {
        peak = (std::max)(peak, held + peaks[to_size(c)]);
        held += block_of(sizes[to_size(c)].contribution);
    }
    return (std::max)(peak, held + front);
}

Offset best_of(std::vector<Index> children,
               std::span<const Offset> peaks,
               std::span<const Sizes> sizes,
               Offset front)
{
    std::ranges::sort(children);
    Offset best = sequenced(children, peaks, sizes, front);
    while (std::ranges::next_permutation(children).found)
    {
        best = (std::min)(best, sequenced(children, peaks, sizes, front));
    }
    return best;
}

Offset minimum(const Fronts &tree)
{
    const Children children(tree.parent);
    std::vector<Offset> peaks(tree.parent.size());
    for (Index node = 0; node < children.size(); ++node)
    {
        const std::span<const Index> below = children.of(node);
        const Offset front = block_of(tree.sizes[to_size(node)].front);
        peaks[to_size(node)] = best_of({below.begin(), below.end()}, peaks, tree.sizes, front);
    }
    const std::span<const Index> roots = children.roots();
    return best_of({roots.begin(), roots.end()}, peaks, tree.sizes, 0);
}

}

TEST(StackTest, Block)
{
    EXPECT_EQ(block_of(0), Offset{0});
    EXPECT_EQ(block_of(7), Offset{49});
    EXPECT_EQ(block_of(100000), Offset{10000000000});
}

TEST(StackTest, Single)
{
    Children children(std::vector<Index>{kRoot});
    EXPECT_EQ(arrange(children, std::vector<Sizes>{{.front = 3, .contribution = 0}}), Offset{9});
}

TEST(StackTest, Order)
{
    const std::vector<Index> parent{3, 3, 3, kRoot};
    const std::vector<Sizes> sizes{{.front = 2, .contribution = 1},
                                   {.front = 6, .contribution = 2},
                                   {.front = 4, .contribution = 3},
                                   {.front = 5, .contribution = 0}};
    Children children(parent);
    EXPECT_EQ(arrange(children, sizes), Offset{39});
    EXPECT_EQ(std::vector<Index>(children.of(3).begin(), children.of(3).end()),
              (std::vector<Index>{1, 2, 0}));
}

TEST(StackTest, Minimum)
{
    for (std::uint64_t seed = 1; seed <= 60; ++seed)
    {
        const Fronts tree = drawn(seed, 4 + to_index(seed % 17));
        Children children(tree.parent);
        const Offset peak = arrange(children, tree.sizes);
        EXPECT_EQ(peak, minimum(tree)) << seed;
        EXPECT_EQ(peak, simulated(children, tree.sizes)) << seed;
    }
}

TEST(StackTest, Saturated)
{
    constexpr Index kLargest = (std::numeric_limits<Index>::max)();
    constexpr Offset kMost = (std::numeric_limits<Offset>::max)();
    const Sizes child{.front = kLargest, .contribution = kLargest - 1};
    const Sizes root{.front = kLargest, .contribution = 0};
    Children pair(std::vector<Index>{2, 2, kRoot});
    EXPECT_EQ(arrange(pair, std::vector<Sizes>{child, child, root}), kMost);
    Children triple(std::vector<Index>{3, 3, 3, kRoot});
    EXPECT_EQ(arrange(triple, std::vector<Sizes>{child, child, child, root}), kMost);
    const Sizes leaf{.front = kLargest, .contribution = Index{1} << 30};
    const Sizes small{.front = 1, .contribution = 0};
    Children nested(std::vector<Index>{1, 4, 3, 4, kRoot});
    EXPECT_EQ(arrange(nested, std::vector<Sizes>{leaf, child, leaf, child, small}), kMost);
}
