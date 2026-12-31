#include "linalg/front/step.hpp"

#include "core/numbers.hpp"
#include "entries.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/sparse/block.hpp"
#include "tiles/tiles.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::linalg::apply_pivot;
using biyos::linalg::Block;
using biyos::linalg::Native;
using biyos::linalg::nonfinite_of;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::test::Entry;
using biyos::test::front_of;
using biyos::test::Pivots;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

const std::vector<Entry> kEntries{{0, 0, 2.0},
                                  {1, 0, 4.0},
                                  {2, 0, 6.0},
                                  {1, 1, 5.0},
                                  {2, 1, 7.0},
                                  {2, 2, 8.0}};
const Pivots kDouble{.main = {2.0}, .below = {0.0}, .sizes = {1}};

}

TEST(StepTest, Nonfinite)
{
    Block square(3, 3);
    const Tile<Real> tile = tile_of(square);
    EXPECT_EQ(nonfinite_of(tile, 0, 3), 0);
    tile.at(0, 2) = kNan;
    EXPECT_EQ(nonfinite_of(tile, 0, 3), 0);
    tile.at(2, 0) = kNan;
    EXPECT_EQ(nonfinite_of(tile, 0, 3), 2);
    EXPECT_EQ(nonfinite_of(tile, 0, 2), 1);
    EXPECT_EQ(nonfinite_of(tile, 1, 3), 0);
    EXPECT_EQ(nonfinite_of(tile, 2, 3), 0);
    tile.at(1, 1) = -kInfinity;
    EXPECT_EQ(nonfinite_of(tile, 0, 3), 3);
    EXPECT_EQ(nonfinite_of(tile, 1, 3), 1);
    EXPECT_EQ(nonfinite_of(tile, 0, 0), 0);
}

TEST(StepTest, Pivot)
{
    Block front = front_of(3, kEntries);
    Block copies(3, 1);
    const Tile<Real> tile = tile_of(front);
    Native kernel;
    apply_pivot(kernel, tile, 0, kDouble.view(), tile_of(copies));
    EXPECT_EQ(tile.at(0, 0), 2.0);
    EXPECT_EQ(tile.at(1, 0), 2.0);
    EXPECT_EQ(tile.at(2, 0), 3.0);
    EXPECT_EQ(tile.at(1, 1), -3.0);
    EXPECT_EQ(tile.at(2, 1), -5.0);
    EXPECT_EQ(tile.at(2, 2), -10.0);
}

TEST(StepTest, Leading)
{
    Block front = front_of(3, kEntries);
    Block copies(3, 1);
    Native kernel;
    const Tile<Real> leading = tile_of(front).part(0, 0, {3, 2});
    apply_pivot(kernel, leading, 0, kDouble.view(), tile_of(copies));
    EXPECT_EQ(front.at(2, 0), 3.0);
    EXPECT_EQ(front.at(1, 1), -3.0);
    EXPECT_EQ(front.at(2, 1), -5.0);
    EXPECT_EQ(front.at(2, 2), 8.0);
    EXPECT_EQ(copies.at(1, 0), 4.0);
    EXPECT_EQ(copies.at(2, 0), 6.0);
}
