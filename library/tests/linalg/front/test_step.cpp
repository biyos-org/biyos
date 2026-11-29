#include "linalg/front/step.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/sparse/block.hpp"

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

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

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
    Block square(3, 3);
    const Tile<Real> tile = tile_of(square);
    tile.at(0, 0) = 2.0;
    tile.at(1, 0) = 4.0;
    tile.at(2, 0) = 6.0;
    tile.at(1, 1) = 5.0;
    tile.at(2, 1) = 7.0;
    tile.at(2, 2) = 8.0;
    const std::vector<Real> main{2.0};
    const std::vector<Real> below{0.0};
    const std::vector<Index> sizes{1};
    std::vector<Real> work(2);
    Native kernel;
    apply_pivot(kernel, tile, 0, {.main = main, .below = below, .sizes = sizes}, work);
    EXPECT_EQ(tile.at(0, 0), 2.0);
    EXPECT_EQ(tile.at(1, 0), 2.0);
    EXPECT_EQ(tile.at(2, 0), 3.0);
    EXPECT_EQ(tile.at(1, 1), -3.0);
    EXPECT_EQ(tile.at(2, 1), -5.0);
    EXPECT_EQ(tile.at(2, 2), -10.0);
}
