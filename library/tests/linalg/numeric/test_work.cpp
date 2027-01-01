#include "linalg/numeric/solve/work.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <numeric>
#include <vector>

namespace
{

using biyos::ErrorKind;
using biyos::Index;
using biyos::Offset;
using biyos::Real;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::Block;
using biyos::linalg::Diagonal;
using biyos::linalg::Elimination;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::linalg::numeric::Extent;
using biyos::linalg::numeric::extent_of;
using biyos::linalg::numeric::Room;
using biyos::linalg::numeric::Shelf;
using biyos::linalg::numeric::Store;
using biyos::linalg::numeric::Work;
using biyos::linalg::symbolic::Children;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::Node;
using biyos::test::failure;

constexpr Room kRoom{.values = 40, .rows = 20, .stack = 0, .held = 0, .front = 5};
const std::vector<Shelf> kShelves{{.room = kRoom, .base = 0}};
constexpr Extent kExtent{.front = 4, .held = 6};
constexpr Index kWidth = 2;

const std::vector<Index> kParents{2, 2, 4, 4, kRoot};
const std::vector<Node> kNodes{{.start = 0, .stop = 1, .front = 3, .parent = 2},
                               {.start = 1, .stop = 3, .front = 4, .parent = 2},
                               {.start = 3, .stop = 4, .front = 3, .parent = 4},
                               {.start = 4, .stop = 5, .front = 2, .parent = 4},
                               {.start = 5, .stop = 7, .front = 2, .parent = kRoot}};

struct Kept
{
    Index front;
    Index summed;
    Index count;
};

const std::vector<Kept> kKept{{.front = 3, .summed = 1, .count = 0},
                              {.front = 4, .summed = 2, .count = 2},
                              {.front = 5, .summed = 4, .count = 3},
                              {.front = 2, .summed = 1, .count = 1},
                              {.front = 3, .summed = 3, .count = 3}};

void keep(Store &store, Index node, const Kept &kept)
{
    store.open(0, node, kept.front, kept.summed);
    std::vector<Index> permutation(to_size(kept.summed));
    std::iota(permutation.begin(), permutation.end(), 0);
    const std::vector<Real> main(to_size(kept.count), 1.0);
    const std::vector<Real> below(to_size(kept.count), 0.0);
    const std::vector<Index> sizes(to_size(kept.count), 1);
    const Elimination elimination{.count = kept.count,
                                  .permutation = permutation,
                                  .d = Diagonal{.main = main, .below = below, .sizes = sizes},
                                  .counts = {},
                                  .claim = biyos::linalg::Report::Claim::Exact};
    const Block front(kept.front, kept.front);
    store.keep(node, elimination, tile_of(front));
}

}

TEST(WorkTest, Analysed)
{
    const Extent extent = extent_of(kNodes, Children(kParents));
    EXPECT_EQ(extent.front, 4);
    EXPECT_EQ(extent.held, Offset{4});
}

TEST(WorkTest, Factored)
{
    Store store;
    store.reserve(kShelves, 10, 5);
    for (std::size_t node = 0; node < kKept.size(); ++node)
    {
        keep(store, to_index(node), kKept[node]);
    }
    const Extent extent = extent_of(store, Children(kParents));
    EXPECT_EQ(extent.front, 5);
    EXPECT_EQ(extent.held, Offset{5});
}

TEST(WorkTest, Front)
{
    Work work;
    work.reserve(3, kExtent, kWidth);
    const Tile<Real> front = work.front(kExtent.front, kWidth);
    EXPECT_EQ(front.rows(), 4);
    EXPECT_EQ(front.columns(), 2);
    EXPECT_EQ(front.stride(), 4);
    front.at(3, 1) = 5.0;
    EXPECT_EQ(work.front(kExtent.front, kWidth).at(3, 1), 0.0);
    EXPECT_EQ(work.front(0, kWidth).stride(), 1);
    EXPECT_EQ(failure([&] { work.front(kExtent.front + 1, kWidth); }, ErrorKind::Internal),
              "internal error: solve workspace: front is past the capacity");
}

TEST(WorkTest, Held)
{
    Work work;
    work.reserve(3, kExtent, kWidth);
    const Tile<Real> held = work.held(4, 4, 2);
    EXPECT_EQ(held.stride(), 4);
    held.at(3, 1) = 5.0;
    EXPECT_EQ(work.held(10, 1, 2).at(0, 1), 5.0);
    EXPECT_EQ(work.held(12, 0, 2).stride(), 1);
    EXPECT_EQ(failure([&] { work.held(5, 4, 2); }, ErrorKind::Internal),
              "internal error: solve workspace: held are past the capacity");
}

TEST(WorkTest, Map)
{
    Work work;
    work.reserve(3, kExtent, kWidth);
    EXPECT_EQ(work.map(4).size(), 4U);
    EXPECT_EQ(work.position().size(), 3U);
    EXPECT_EQ(failure([&] { work.map(5); }, ErrorKind::Internal),
              "internal error: solve workspace: map is past the capacity");
}

TEST(WorkTest, Grown)
{
    Work work;
    work.reserve(3, kExtent, kWidth);
    EXPECT_FALSE(work.grow({.front = 1, .held = 1}, 1));
    EXPECT_EQ(work.front(kExtent.front, kWidth).rows(), 4);
    EXPECT_EQ(work.held(0, 6, 2).rows(), 6);
    EXPECT_EQ(work.map(4).size(), 4U);
    EXPECT_TRUE(work.grow({.front = 5, .held = 7}, 3));
    EXPECT_EQ(work.front(5, 3).rows(), 5);
    EXPECT_EQ(work.held(0, 7, 3).rows(), 7);
    EXPECT_EQ(work.map(5).size(), 5U);
    EXPECT_TRUE(work.grow({.front = 1, .held = 9}, 3));
    EXPECT_EQ(work.held(0, 9, 3).rows(), 9);
    EXPECT_EQ(work.position().size(), 3U);
}

TEST(WorkTest, Reserve)
{
    Work work;
    work.reserve(3, kExtent, kWidth);
    work.reserve(1, {.front = 1, .held = 1}, 1);
    EXPECT_EQ(work.position().size(), 1U);
    EXPECT_EQ(work.front(1, 1).rows(), 1);
    EXPECT_EQ(failure([&] { work.front(2, 1); }, ErrorKind::Internal),
              "internal error: solve workspace: front is past the capacity");
    EXPECT_EQ(failure([&] { work.held(0, 2, 1); }, ErrorKind::Internal),
              "internal error: solve workspace: held are past the capacity");
    EXPECT_EQ(failure([&] { work.map(2); }, ErrorKind::Internal),
              "internal error: solve workspace: map is past the capacity");
}
