#include "linalg/numeric/solve/work.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/solve/cut.hpp"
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
using biyos::linalg::numeric::Cut;
using biyos::linalg::numeric::Extent;
using biyos::linalg::numeric::Room;
using biyos::linalg::numeric::Shelf;
using biyos::linalg::numeric::Store;
using biyos::linalg::numeric::Work;
using biyos::linalg::symbolic::Children;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::Node;
using biyos::linalg::symbolic::parents_of;
using biyos::test::failure;

constexpr Room kRoom{.values = 1200, .rows = 80, .stack = 0, .held = 0, .front = 31};
const std::vector<Shelf> kShelves{{.room = kRoom, .base = 0}};
constexpr Extent kExtent{.front = 4, .held = 6};
constexpr Index kSize = 4;
constexpr Index kWidth = 2;

const std::vector<Node> kNodes{{.start = 0, .stop = 1, .front = 30, .parent = 2},
                               {.start = 1, .stop = 2, .front = 30, .parent = 2},
                               {.start = 2, .stop = 4, .front = 2, .parent = kRoot}};

struct Kept
{
    Index front;
    Index summed;
    Index count;
};

const std::vector<Kept> kKept{{.front = 30, .summed = 1, .count = 0},
                              {.front = 31, .summed = 1, .count = 1},
                              {.front = 3, .summed = 3, .count = 3}};

Cut cut_of(const std::vector<Node> &nodes)
{
    return Cut(nodes, Children(parents_of(nodes)), {.part = 1, .tree = 0});
}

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
    Work work;
    const Extent extent = work.place(kNodes, cut_of(kNodes));
    EXPECT_EQ(extent.front, 30);
    EXPECT_EQ(extent.held, Offset{4});
    work.reserve(kSize, extent, kWidth);
    EXPECT_EQ(work.held(0, kWidth).rows(), 2);
    EXPECT_EQ(work.held(1, kWidth).rows(), 2);
    EXPECT_EQ(work.held(2, kWidth).rows(), 0);
}

TEST(WorkTest, Factored)
{
    Store store;
    store.reserve(kShelves, kSize, 3);
    for (std::size_t node = 0; node < kKept.size(); ++node)
    {
        keep(store, to_index(node), kKept[node]);
    }
    Work work;
    const Extent extent = work.place(store, cut_of(kNodes));
    EXPECT_EQ(extent.front, 31);
    EXPECT_EQ(extent.held, Offset{6});
    work.reserve(kSize, extent, kWidth);
    EXPECT_EQ(work.held(1, kWidth).rows(), 3);
}

TEST(WorkTest, Sums)
{
    Work work;
    work.reserve(kSize, kExtent, kWidth);
    const Tile<Real> sums = work.sums(kWidth);
    EXPECT_EQ(sums.rows(), kSize);
    EXPECT_EQ(sums.columns(), kWidth);
    EXPECT_EQ(sums.stride(), kSize);
    sums.at(kSize - 1, 1) = 5.0;
    EXPECT_EQ(work.sums(kWidth).at(kSize - 1, 1), 5.0);
    EXPECT_EQ(failure([&] { work.sums(kWidth + 1); }, ErrorKind::Internal),
              "internal error: solve workspace: sums are past the capacity");
}

TEST(WorkTest, Front)
{
    Work work;
    work.reserve(kSize, kExtent, kWidth);
    const Tile<Real> front = work.front(kExtent.front, kWidth);
    EXPECT_EQ(front.rows(), 4);
    EXPECT_EQ(front.columns(), 2);
    EXPECT_EQ(front.stride(), 4);
    EXPECT_EQ(work.front(0, kWidth).stride(), 1);
    EXPECT_EQ(failure([&] { work.front(kExtent.front + 1, kWidth); }, ErrorKind::Internal),
              "internal error: solve workspace: front is past the capacity");
}

TEST(WorkTest, Held)
{
    Work work;
    const Extent extent = work.place(kNodes, cut_of(kNodes));
    work.reserve(kSize, extent, kWidth);
    work.held(0, kWidth).at(1, 1) = 5.0;
    work.held(1, kWidth).at(0, 0) = 6.0;
    EXPECT_EQ(work.held(0, kWidth).at(1, 1), 5.0);
    EXPECT_EQ(work.held(2, kWidth).stride(), 1);
    EXPECT_EQ(failure([&] { work.held(1, kWidth + 1); }, ErrorKind::Internal),
              "internal error: solve workspace: held sums are past the capacity");
}

TEST(WorkTest, Grown)
{
    Work work;
    work.reserve(kSize, kExtent, kWidth);
    EXPECT_FALSE(work.grow({.front = 1, .held = 1}, 1));
    EXPECT_EQ(work.front(kExtent.front, kWidth).rows(), 4);
    EXPECT_TRUE(work.grow({.front = 5, .held = 6}, kWidth));
    EXPECT_EQ(work.front(5, kWidth).rows(), 5);
    EXPECT_TRUE(work.grow({.front = 1, .held = 7}, kWidth));
    EXPECT_TRUE(work.grow({.front = 1, .held = 1}, kWidth + 1));
    EXPECT_EQ(work.sums(kWidth + 1).columns(), 3);
    EXPECT_EQ(work.front(3, kWidth + 1).rows(), 3);
}

TEST(WorkTest, Reserve)
{
    Work work;
    work.reserve(kSize, kExtent, kWidth);
    work.reserve(1, {.front = 1, .held = 1}, 1);
    EXPECT_EQ(work.sums(1).rows(), 1);
    EXPECT_EQ(work.front(1, 1).rows(), 1);
    EXPECT_EQ(failure([&] { work.front(2, 1); }, ErrorKind::Internal),
              "internal error: solve workspace: front is past the capacity");
    EXPECT_EQ(failure([&] { work.sums(2); }, ErrorKind::Internal),
              "internal error: solve workspace: sums are past the capacity");
}
