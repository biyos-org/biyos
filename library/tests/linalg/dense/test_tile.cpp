#include "linalg/dense/tile.hpp"

#include "core/numbers.hpp"
#include "held.hpp"
#include "linalg/sparse/block.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <numeric>
#include <span>
#include <vector>

namespace
{

using biyos::Real;
using biyos::linalg::Block;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::test::held;
using biyos::test::refusal;

std::vector<Real> counted(std::size_t n)
{
    std::vector<Real> values(n);
    std::iota(values.begin(), values.end(), 0.0);
    return values;
}

}

TEST(TileTest, Strided)
{
    std::vector<Real> values = counted(11);
    const Tile<Real> tile(values, {3, 3}, 4);
    EXPECT_EQ(tile.rows(), 3);
    EXPECT_EQ(tile.columns(), 3);
    EXPECT_EQ(tile.stride(), 4);
    EXPECT_EQ(tile.at(2, 1), 6.0);
    EXPECT_EQ(held(std::span<const Real>(tile.column(2))), (std::vector<Real>{8.0, 9.0, 10.0}));
    tile.at(0, 1) = -1.0;
    EXPECT_EQ(values[4], -1.0);
}

TEST(TileTest, Part)
{
    std::vector<Real> values = counted(12);
    const Tile<Real> tile(values, {4, 3}, 4);
    const Tile<Real> part = tile.part(1, 1, {2, 2});
    EXPECT_EQ(part.rows(), 2);
    EXPECT_EQ(part.columns(), 2);
    EXPECT_EQ(part.stride(), 4);
    EXPECT_EQ(part.at(0, 0), 5.0);
    EXPECT_EQ(part.at(1, 1), 10.0);
    EXPECT_EQ(part.data(), values.data() + 5);
    EXPECT_EQ(tile.part(3, 2, {1, 1}).at(0, 0), 11.0);
    EXPECT_EQ(tile.part(0, 0, {4, 3}).at(3, 2), 11.0);
}

TEST(TileTest, Empty)
{
    std::vector<Real> values = counted(6);
    const Tile<Real> tile(values, {3, 2}, 3);
    EXPECT_EQ(tile.part(3, 2, {0, 0}).rows(), 0);
    EXPECT_EQ(tile.part(1, 2, {2, 0}).rows(), 2);
    EXPECT_EQ(tile.part(3, 0, {0, 2}).columns(), 2);
    const Tile<Real> none(std::span<Real>(), {0, 4}, 1);
    EXPECT_EQ(none.columns(), 4);
    EXPECT_TRUE(none.column(3).empty());
    EXPECT_TRUE(tile.part(3, 0, {0, 2}).column(1).empty());
    const Tile<Real> narrow(std::span<Real>(), {5, 0}, 5);
    EXPECT_EQ(narrow.rows(), 5);
}

TEST(TileTest, Const)
{
    std::vector<Real> values = counted(4);
    const Tile<Real> tile(values, {2, 2}, 2);
    const Tile<const Real> view = tile;
    EXPECT_EQ(view.at(1, 1), 3.0);
    EXPECT_EQ(view.stride(), 2);
    EXPECT_EQ(view.column(1).data(), values.data() + 2);
}

TEST(TileTest, Block)
{
    Block block(3, 2);
    const Tile<Real> tile = tile_of(block);
    tile.at(2, 1) = 4.0;
    EXPECT_EQ(block.at(2, 1), 4.0);
    EXPECT_EQ(tile.stride(), 3);
    const Block &fixed = block;
    const Tile<const Real> view = tile_of(fixed);
    EXPECT_EQ(view.at(2, 1), 4.0);
    EXPECT_EQ(view.columns(), 2);
    const Block empty(0, 3);
    EXPECT_EQ(tile_of(empty).stride(), 1);
    EXPECT_EQ(tile_of(empty).columns(), 3);
}

TEST(TileTest, Refused)
{
    std::vector<Real> values = counted(6);
    std::span<Real> all(values);
    EXPECT_EQ(refusal([&] { Tile<Real>(all, {-1, 2}, 3); }),
              "invalid argument: tile: shape -1 x 2 is negative");
    EXPECT_EQ(refusal([&] { Tile<Real>(all, {2, -1}, 3); }),
              "invalid argument: tile: shape 2 x -1 is negative");
    EXPECT_EQ(refusal([&] { Tile<Real>(all, {3, 2}, 2); }),
              "invalid argument: tile: stride 2 is below 3");
    EXPECT_EQ(refusal([&] { Tile<Real>(all, {0, 2}, 0); }),
              "invalid argument: tile: stride 0 is below 1");
    EXPECT_EQ(refusal([&] { Tile<Real>(all, {3, 2}, 4); }),
              "invalid argument: tile: 3 x 2 at stride 4 needs 7 values, given 6");
    EXPECT_EQ(Tile<Real>(all, {3, 2}, 3).rows(), 3);
}

TEST(TileTest, Outside)
{
    std::vector<Real> values = counted(6);
    const Tile<Real> tile(values, {3, 2}, 3);
    EXPECT_EQ(refusal([&] { (void)tile.part(-1, 0, {1, 1}); }),
              "invalid argument: tile: part 1 x 1 at -1, 0 is outside 3 x 2");
    EXPECT_EQ(refusal([&] { (void)tile.part(0, -1, {1, 1}); }),
              "invalid argument: tile: part 1 x 1 at 0, -1 is outside 3 x 2");
    EXPECT_EQ(refusal([&] { (void)tile.part(2, 0, {2, 1}); }),
              "invalid argument: tile: part 2 x 1 at 2, 0 is outside 3 x 2");
    EXPECT_EQ(refusal([&] { (void)tile.part(0, 1, {1, 2}); }),
              "invalid argument: tile: part 1 x 2 at 0, 1 is outside 3 x 2");
    EXPECT_EQ(refusal([&] { (void)tile.part(4, 0, {0, 1}); }),
              "invalid argument: tile: part 0 x 1 at 4, 0 is outside 3 x 2");
    EXPECT_EQ(refusal([&] { (void)tile.part(0, 3, {1, 0}); }),
              "invalid argument: tile: part 1 x 0 at 0, 3 is outside 3 x 2");
    EXPECT_EQ(refusal([&] { (void)tile.part(0, 0, {-1, 1}); }),
              "invalid argument: tile: shape -1 x 1 is negative");
    EXPECT_EQ(refusal([&] { (void)tile.part(3, 2, {-1, -1}); }),
              "invalid argument: tile: shape -1 x -1 is negative");
}
