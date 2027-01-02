#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/kernel/tiled.hpp"
#include "linalg/product/absorb.hpp"
#include "linalg/sparse/block.hpp"
#include "tiles/sources.hpp"
#include "tiles/tiles.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Pool;
using biyos::Real;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::Absorption;
using biyos::linalg::Block;
using biyos::linalg::Diagonal;
using biyos::linalg::Kernel;
using biyos::linalg::kTile;
using biyos::linalg::kWide;
using biyos::linalg::lanes_of;
using biyos::linalg::Native;
using biyos::linalg::Rows;
using biyos::linalg::Shape;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::linalg::Tiled;
using biyos::test::drawn;
using biyos::test::Engine;
using biyos::test::expect_same;
using biyos::test::inside;
using biyos::test::mixed;
using biyos::test::Pivots;
using biyos::test::pivots_of;
using biyos::test::run_of;
using biyos::test::scattered;
using biyos::test::Source;
using biyos::test::source_of;
using biyos::test::views_of;

constexpr std::uint64_t kSeed = 13;
constexpr std::size_t kThreads[] = {1, 2, 8};
constexpr std::size_t kPool = 8;
constexpr Index kMost = 90;

struct Product
{
    Shape target;
    Index inner;
};

constexpr Product kSchurs[] = {
    {{300, 280}, 6},
    {{256, 256}, 3},
    {{kWide - 1, kWide - 1}, 2},
    {{330, 320}, 0},
    {{9, 4}, 5},
};

constexpr Product kUpdates[] = {
    {{40, 300}, 5},
    {{3, kWide}, 2},
    {{7, kWide - 1}, 4},
    {{0, 300}, 2},
};

Shape square(Index strips)
{
    return {strips * kTile, strips * kTile};
}

Index ended(Index strips, std::size_t lanes)
{
    std::vector<Index> busy(lanes, 0);
    for (Index height = strips; height > 0; --height)
    {
        *std::ranges::min_element(busy) += height;
    }
    return *std::ranges::max_element(busy);
}

using Multiply = void (Kernel::*)(Tile<Real>, Tile<const Real>, Tile<const Real>);

class Probe final : public Kernel
{
  public:
    explicit Probe(bool refuse) noexcept : refuse_(refuse) {}

    Capabilities capabilities() const noexcept override
    {
        return {.invariant = false, .repeatable = false};
    }

    std::size_t runs() const noexcept { return runs_; }

    const std::vector<Index> &heights() const noexcept { return heights_; }

  private:
    void do_update(Tile<Real> target, Tile<const Real>, Tile<const Real>) override
    {
        touch(target.rows());
    }
    void do_schur(Tile<Real> target, Tile<const Real>, Tile<const Real>) override
    {
        touch(target.rows());
    }
    void do_forward(Tile<const Real>, Tile<Real>) override {}
    void do_backward(Tile<const Real>, Tile<Real>) override {}
    void do_divide_rows(Tile<Real>, const Diagonal &) override {}
    void do_divide_columns(Tile<Real>, const Diagonal &) override {}
    void do_extend_add(Tile<const Real>, Rows, Tile<Real>) override {}
    void do_absorb(const Absorption &absorption) override { touch(absorption.target.rows()); }
    void do_gather(Tile<const Real>, Rows, Tile<Real>) override {}
    void do_scatter(Tile<const Real>, Rows, Tile<Real>) override {}
    void do_scatter_add(Tile<const Real>, Rows, Tile<Real>) override {}

    void touch(Index height)
    {
        ++runs_;
        {
            const std::lock_guard lock(mutex_);
            heights_.push_back(height);
        }
        if (refuse_)
        {
            throw std::runtime_error("refused");
        }
    }

    bool refuse_;
    std::atomic<std::size_t> runs_{0};
    std::mutex mutex_;
    std::vector<Index> heights_;
};

class TiledTest : public testing::Test
{
  protected:
    void expect_product(const Product &product, Multiply multiply)
    {
        const Block l = drawn(engine_, {product.target.rows, product.inner});
        const Block w = drawn(engine_, {product.target.columns, product.inner});
        const Block start = drawn(engine_, product.target);
        Block want = start;
        (native_.*multiply)(inside(want), inside(l), inside(w));
        for (const std::size_t threads : kThreads)
        {
            Tiled tiled(native_, pool_, threads);
            Block have = start;
            (tiled.*multiply)(inside(have), inside(l), inside(w));
            expect_same(have, want);
        }
    }

    void multiplied(Tiled &tiled, Shape target, Multiply multiply)
    {
        Block block(target.rows, target.columns);
        const Block l(target.rows, 1);
        const Block w(target.columns, 1);
        (tiled.*multiply)(tile_of(block), tile_of(l), tile_of(w));
    }

    std::size_t probed(Shape target, Multiply multiply)
    {
        Probe probe(false);
        Tiled tiled(probe, pool_, kPool);
        multiplied(tiled, target, multiply);
        return probe.runs();
    }

    std::size_t started(Tiled &tiled, Shape target)
    {
        multiplied(tiled, target, &Kernel::schur);
        return pool_.workers() + 1;
    }

    std::size_t banded(Index columns, const std::vector<Index> &heights)
    {
        Probe probe(false);
        Tiled tiled(probe, pool_, kPool);
        Block block(columns, columns);
        std::vector<Source> sources;
        for (const Index height : heights)
        {
            sources.push_back(source_of(engine_, mixed(1), run_of(0, height)));
        }
        tiled.absorb(tile_of(block), views_of(sources), run_of(0, columns));
        return probe.runs();
    }

    Engine engine_{kSeed};
    Native native_;
    Pool pool_{kPool};
};

TEST_F(TiledTest, Capabilities)
{
    const Tiled native(native_, pool_, kPool);
    EXPECT_TRUE(native.capabilities().invariant);
    EXPECT_TRUE(native.capabilities().repeatable);
    EXPECT_TRUE(native.capabilities().certified);
    Probe probe(false);
    const Tiled probed(probe, pool_, kPool);
    EXPECT_FALSE(probed.capabilities().invariant);
    EXPECT_FALSE(probed.capabilities().repeatable);
    EXPECT_FALSE(probed.capabilities().certified);
}

TEST_F(TiledTest, Schur)
{
    for (const Product &product : kSchurs)
    {
        expect_product(product, &Kernel::schur);
    }
}

TEST_F(TiledTest, Update)
{
    for (const Product &product : kUpdates)
    {
        expect_product(product, &Kernel::update);
    }
}

TEST_F(TiledTest, Strips)
{
    EXPECT_EQ(probed({kWide - 1, kWide - 1}, &Kernel::schur), 1U);
    EXPECT_EQ(probed({kWide, kWide}, &Kernel::schur), to_size(kWide / kTile));
    EXPECT_EQ(probed({330, 5 * kTile}, &Kernel::schur), 5U);
    EXPECT_EQ(probed({330, 5 * kTile + 1}, &Kernel::schur), 6U);
    EXPECT_EQ(probed({4, kWide - 1}, &Kernel::update), 1U);
    EXPECT_EQ(probed({4, kWide + 1}, &Kernel::update), 5U);
}

TEST_F(TiledTest, Absorb)
{
    const Index size = 330;
    const std::vector<Index> places = run_of(0, size);
    std::vector<Source> sources;
    for (const Index pivots : {1, 5, 40})
    {
        sources.push_back(source_of(engine_, mixed(pivots), scattered(engine_, 190, size)));
        sources.push_back(source_of(engine_, mixed(pivots), run_of(10 * pivots / 4, 150)));
    }
    for (const Index columns : {size, kWide, kWide - 1})
    {
        const Block start = drawn(engine_, {size, columns});
        Block want = start;
        native_.absorb(inside(want), views_of(sources), places);
        for (const std::size_t threads : kThreads)
        {
            Tiled tiled(native_, pool_, threads);
            Block have = start;
            tiled.absorb(inside(have), views_of(sources), places);
            expect_same(have, want);
        }
    }
}

TEST_F(TiledTest, Bands)
{
    EXPECT_EQ(banded(kWide - 1, {kWide - 1}), 1U);
    EXPECT_EQ(banded(kWide, {}), 1U);
    EXPECT_EQ(banded(kWide, {0, 1}), 1U);
    EXPECT_EQ(banded(kWide, {2, 4}), 3U);
    EXPECT_EQ(banded(kWide, {kWide, 1}), to_size(kWide / kTile));
    EXPECT_EQ(banded(kWide + 1, {kWide, 1}), to_size(kWide / kTile + 1));
}

TEST_F(TiledTest, Needed)
{
    EXPECT_EQ(lanes_of({1, 1}), 1U);
    EXPECT_EQ(lanes_of(square(1)), 1U);
    EXPECT_EQ(lanes_of(square(5)), 3U);
    EXPECT_EQ(lanes_of(square(16)), 9U);
    EXPECT_EQ(lanes_of({7 * kTile + 2, 6 * kTile}), 4U);
    EXPECT_EQ(lanes_of({6 * kTile, 4 * kTile}), 3U);
    EXPECT_EQ(lanes_of({400 * kTile, 16 * kTile}), 16U);
}

TEST_F(TiledTest, Busy)
{
    for (Index strips = 2; strips <= kMost; ++strips)
    {
        SCOPED_TRACE(strips);
        const std::size_t lanes = lanes_of(square(strips));
        EXPECT_EQ(ended(strips, lanes), strips);
        EXPECT_GT(ended(strips, lanes - 1), strips);
    }
}

TEST_F(TiledTest, Tallest)
{
    Probe probe(false);
    Tiled tiled(probe, pool_, 1);
    multiplied(tiled, square(6), &Kernel::schur);
    EXPECT_EQ(probe.heights().size(), 6U);
    EXPECT_TRUE(std::ranges::is_sorted(probe.heights(), std::ranges::greater{}));
}

TEST_F(TiledTest, Widened)
{
    Probe probe(false);
    Tiled tiled(probe, pool_, kPool);
    EXPECT_EQ(tiled.widest(), 1U);
    EXPECT_EQ(started(tiled, square(5)), 3U);
    EXPECT_EQ(started(tiled, square(11)), 6U);
    EXPECT_EQ(started(tiled, square(5)), 6U);
    EXPECT_EQ(tiled.widest(), 6U);
    EXPECT_EQ(started(tiled, square(40)), kPool);
    EXPECT_EQ(tiled.widest(), 21U);
}

TEST_F(TiledTest, Started)
{
    Probe probe(false);
    Tiled tiled(probe, pool_, kPool, 6);
    EXPECT_EQ(started(tiled, square(5)), 6U);
    EXPECT_EQ(tiled.widest(), 3U);
    Tiled bounded(probe, pool_, 2, 6);
    EXPECT_EQ(started(bounded, square(5)), 2U);
}

TEST_F(TiledTest, EveryStrip)
{
    EXPECT_EQ(probed({4, to_index(kPool) * kTile}, &Kernel::update), kPool);
    EXPECT_EQ(pool_.workers() + 1, kPool);
}

TEST_F(TiledTest, EveryBand)
{
    const Index columns = 11 * kTile;
    EXPECT_EQ(banded(columns, {columns}), 11U);
    EXPECT_EQ(pool_.workers() + 1, 6U);
}

TEST_F(TiledTest, Refused)
{
    Probe probe(true);
    Tiled tiled(probe, pool_, kPool);
    Block target(300, 300);
    const Block l(300, 1);
    const Block w(300, 1);
    const auto schur = [&] { tiled.schur(tile_of(target), tile_of(l), tile_of(w)); };
    EXPECT_THROW(schur(), std::runtime_error);
    const auto update = [&] { tiled.update(tile_of(target), tile_of(l), tile_of(w)); };
    EXPECT_THROW(update(), std::runtime_error);
    const Source source = source_of(engine_, mixed(3), run_of(0, 300));
    const std::vector<Index> places = run_of(0, 300);
    const auto absorb = [&] { tiled.absorb(tile_of(target), views_of({source}), places); };
    EXPECT_THROW(absorb(), std::runtime_error);
}

TEST_F(TiledTest, Solves)
{
    const Block l = drawn(engine_, {40, 36});
    const Block start = drawn(engine_, {40, 3});
    Tiled tiled(native_, pool_, kPool);
    Block want = start;
    Block have = start;
    native_.forward(inside(l), inside(want));
    tiled.forward(inside(l), inside(have));
    expect_same(have, want);
    native_.backward(inside(l), inside(want));
    tiled.backward(inside(l), inside(have));
    expect_same(have, want);
}

TEST_F(TiledTest, Divides)
{
    const Pivots pivots = pivots_of(engine_, {1, 2, 1, 2});
    const Block start = drawn(engine_, {6, 6});
    Tiled tiled(native_, pool_, kPool);
    Block want = start;
    Block have = start;
    native_.divide_rows(inside(want), pivots.view());
    tiled.divide_rows(inside(have), pivots.view());
    expect_same(have, want);
    native_.divide_columns(inside(want), pivots.view());
    tiled.divide_columns(inside(have), pivots.view());
    expect_same(have, want);
}

TEST_F(TiledTest, Moves)
{
    const std::vector<Index> map{4, 1, 5};
    const std::vector<Index> rows{3, 0, 4};
    const Block child = drawn(engine_, {3, 3});
    const Block start = drawn(engine_, {6, 6});
    Tiled tiled(native_, pool_, kPool);
    Block want = start;
    Block have = start;
    native_.extend_add(inside(child), map, inside(want));
    tiled.extend_add(inside(child), map, inside(have));
    expect_same(have, want);
    Block gathered = drawn(engine_, {3, 6});
    Block expected = gathered;
    native_.gather(inside(want), rows, inside(expected));
    tiled.gather(inside(have), rows, inside(gathered));
    expect_same(gathered, expected);
    native_.scatter(inside(gathered), rows, inside(want));
    tiled.scatter(inside(gathered), rows, inside(have));
    expect_same(have, want);
    native_.scatter_add(inside(gathered), rows, inside(want));
    tiled.scatter_add(inside(gathered), rows, inside(have));
    expect_same(have, want);
}

}
