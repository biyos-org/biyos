#include "linalg/numeric/solve/residue.hpp"

#include "core/numbers.hpp"
#include "entries.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::linalg::Block;
using biyos::linalg::Matrix;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::linalg::numeric::Residue;
using biyos::test::assemble;

constexpr Index kSize = 2;
constexpr Index kWidth = 3;

const Matrix kMatrix = assemble(kSize, {{0, 0, 2.0}, {1, 0, 1.0}, {1, 1, 4.0}});

Block filled(Index columns, Real value)
{
    Block block(kSize, columns);
    std::ranges::fill(block.values(), value);
    return block;
}

Residue prepared()
{
    Residue residue;
    residue.prepare(kSize, kMatrix.pattern().entries());
    residue.hold(kMatrix.values());
    return residue;
}

void expect_residue(Residue &residue, Index columns)
{
    const Block side = filled(columns, 10.0);
    const Block solution = filled(columns, 1.0);
    residue.keep(tile_of(side));
    const Tile<Real> rest = residue.of(kMatrix.pattern(), tile_of(solution));
    ASSERT_EQ(rest.columns(), columns);
    for (Index j = 0; j < columns; ++j)
    {
        EXPECT_EQ(rest.at(0, j), 7.0);
        EXPECT_EQ(rest.at(1, j), 5.0);
    }
}

TEST(ResidueTest, Column)
{
    Residue residue = prepared();
    expect_residue(residue, 1);
}

TEST(ResidueTest, Widened)
{
    Residue residue = prepared();
    residue.widen(kWidth);
    expect_residue(residue, kWidth);
    expect_residue(residue, 1);
    residue.widen(1);
    expect_residue(residue, kWidth);
}

}
