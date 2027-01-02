#include "linalg/front/exchanges.hpp"

#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"
#include "tiles/tiles.hpp"

#include <gtest/gtest.h>

#include <utility>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::linalg::Block;
using biyos::linalg::Exchanges;
using biyos::linalg::tile_of;
using biyos::test::below;
using biyos::test::drawn;
using biyos::test::Engine;
using biyos::test::expect_same;

constexpr Index kSize = 12;
constexpr Index kMoves = 40;

void exchange(Block &front, Index i, Index j, Index columns)
{
    for (Index c = 0; c < columns; ++c)
    {
        std::swap(front.at(i, c), front.at(j, c));
    }
}

void expect_settled(Index room)
{
    Engine engine(1);
    Block front = drawn(engine, {kSize, kSize}, 0);
    Block want = front;
    Exchanges exchanges;
    exchanges.prepare(room);
    exchanges.start();
    for (Index k = 0; k < kMoves; ++k)
    {
        const Index columns = k * kSize / kMoves;
        const Index i = columns + below(engine, kSize - columns);
        const Index j = columns + below(engine, kSize - columns);
        exchanges.defer(tile_of(front), i, j, columns);
        exchange(want, i, j, columns);
    }
    exchanges.settle(tile_of(front));
    expect_same(front, want);
}

}

TEST(ExchangeTest, Settled)
{
    expect_settled(kMoves);
}

TEST(ExchangeTest, Full)
{
    expect_settled(3);
}

TEST(ExchangeTest, Deferred)
{
    Engine engine(2);
    Block front = drawn(engine, {kSize, kSize}, 0);
    const Block given = front;
    Exchanges exchanges;
    exchanges.prepare(kMoves);
    exchanges.defer(tile_of(front), 3, 5, 2);
    expect_same(front, given);
    exchanges.start();
    exchanges.settle(tile_of(front));
    expect_same(front, given);
}
