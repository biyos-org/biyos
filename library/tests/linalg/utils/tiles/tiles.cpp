#include "tiles/tiles.hpp"

#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <vector>

namespace biyos::test
{

namespace
{

using linalg::Block;
using linalg::Shape;
using linalg::Tile;
using linalg::tile_of;

constexpr int kMantissa = 52;
constexpr int kDropped = 11;
constexpr Real kPivot = 1.5;
constexpr Real kCoupling = 2.0;
constexpr Real kSpread = 0.5;

Real uniform(Engine &engine)
{
    return std::ldexp(static_cast<Real>(engine() >> kDropped), -kMantissa) - 1.0;
}

Real spread(Engine &engine, Real centre)
{
    return signed_draw(engine, centre + kSpread * uniform(engine));
}

template <typename T> Tile<T> inner(Tile<T> tile, Index margin)
{
    return tile.part(margin, margin, {tile.rows() - 2 * margin, tile.columns() - 2 * margin});
}

}

Pivots pivots_of(Engine &engine, const std::vector<Index> &sizes)
{
    Pivots pivots{.main = {}, .below = {}, .sizes = sizes};
    for (const Index size : sizes)
    {
        if (size == 1)
        {
            pivots.main.push_back(spread(engine, kPivot));
            pivots.below.push_back(uniform(engine));
        }
        else
        {
            pivots.main.push_back(uniform(engine));
            pivots.main.push_back(uniform(engine));
            pivots.below.push_back(spread(engine, kCoupling));
            pivots.below.push_back(uniform(engine));
        }
    }
    return pivots;
}

bool ones_only(const std::vector<Index> &sizes)
{
    for (const Index size : sizes)
    {
        if (size != 1)
        {
            return false;
        }
    }
    return true;
}

Index order_of(const std::vector<Index> &sizes)
{
    Index p = 0;
    for (const Index size : sizes)
    {
        p += size;
    }
    return p;
}

Block drawn(Engine &engine, Shape shape, Index margin)
{
    Block block(shape.rows + 2 * margin, shape.columns + 2 * margin);
    for (Real &value : block.values())
    {
        value = uniform(engine);
    }
    return block;
}

Tile<Real> inside(Block &block, Index margin)
{
    return inner(tile_of(block), margin);
}

Tile<const Real> inside(const Block &block, Index margin)
{
    return inner(tile_of(block), margin);
}

Block leading(const Block &block, Index columns)
{
    Block narrow(block.rows(), columns);
    for (Index j = 0; j < columns; ++j)
    {
        std::ranges::copy(block.column(j), narrow.column(j).begin());
    }
    return narrow;
}

void expect_same(const Block &have, const Block &want)
{
    ASSERT_EQ(have.values().size(), want.values().size());
    for (std::size_t k = 0; k < have.values().size(); ++k)
    {
        EXPECT_EQ(std::bit_cast<Bits>(have.values()[k]), std::bit_cast<Bits>(want.values()[k]))
            << k;
    }
}

}
