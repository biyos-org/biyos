#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "draws.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/sparse/block.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <bit>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace
{

using biyos::Bits;
using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Real;
using biyos::to_size;
using biyos::Tolerances;
using biyos::linalg::Block;
using biyos::linalg::Diagonal;
using biyos::linalg::Kernel;
using biyos::linalg::Native;
using biyos::linalg::Rows;
using biyos::linalg::Shape;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::test::Engine;
using biyos::test::refusal;
using biyos::test::shuffled;
using biyos::test::signed_draw;

constexpr std::uint64_t kSeed = 8;
constexpr Index kMargin = 1;
constexpr int kMantissa = 52;
constexpr int kDropped = 11;
constexpr Real kPivot = 1.5;
constexpr Real kCoupling = 2.0;
constexpr Real kSpread = 0.5;
constexpr Real kLarge = 1e200;
constexpr Real kCoupled = 1e300;

struct Product
{
    Shape target;
    Index inner;
};

constexpr Product kProducts[] = {
    {{5, 3}, 4},
    {{1, 1}, 1},
    {{0, 0}, 2},
    {{4, 0}, 2},
    {{3, 2}, 0},
    {{7, 7}, 7},
    {{9, 4}, 6},
};

constexpr Product kWide = {{0, 3}, 2};

constexpr Index kCounts[] = {0, 1, 4};

const std::vector<Index> kSizes[] = {
    {},
    {1},
    {2},
    {1, 1, 1},
    {2, 1, 2},
    {1, 2, 2, 1},
    {2, 2},
};

struct Pivots
{
    std::vector<Real> main;
    std::vector<Real> below;
    std::vector<Index> sizes;

    Diagonal view() const { return {.main = main, .below = below, .sizes = sizes}; }
};

Real uniform(Engine &engine)
{
    return std::ldexp(static_cast<Real>(engine() >> kDropped), -kMantissa) - 1.0;
}

Real spread(Engine &engine, Real centre)
{
    return signed_draw(engine, centre + kSpread * uniform(engine));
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

Block drawn(Engine &engine, Shape shape)
{
    Block block(shape.rows + 2 * kMargin, shape.columns + 2 * kMargin);
    for (Real &value : block.values())
    {
        value = uniform(engine);
    }
    return block;
}

template <typename T> Tile<T> inner(Tile<T> tile)
{
    return tile.part(kMargin, kMargin, {tile.rows() - 2 * kMargin, tile.columns() - 2 * kMargin});
}

Tile<Real> inside(Block &block)
{
    return inner(tile_of(block));
}

Tile<const Real> inside(const Block &block)
{
    return inner(tile_of(block));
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

void subtract_entry(Tile<Real> target, Tile<const Real> l, Tile<const Real> w, Index i, Index j)
{
    for (Index k = 0; k < l.columns(); ++k)
    {
        target.at(i, j) -= l.at(i, k) * w.at(j, k);
    }
}

void naive_update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    for (Index i = 0; i < target.rows(); ++i)
    {
        for (Index j = 0; j < target.columns(); ++j)
        {
            subtract_entry(target, l, w, i, j);
        }
    }
}

void naive_schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    for (Index i = 0; i < target.rows(); ++i)
    {
        for (Index j = 0; j < target.columns() && j <= i; ++j)
        {
            subtract_entry(target, l, w, i, j);
        }
    }
}

using Multiply = void (Kernel::*)(Tile<Real>, Tile<const Real>, Tile<const Real>);
using NaiveMultiply = void (*)(Tile<Real>, Tile<const Real>, Tile<const Real>);

struct Pair
{
    Real x;
    Real y;
};

Pair divided(const Diagonal &d, Index k, Pair value)
{
    const Real a = d.main[to_size(k)];
    const Real b = d.below[to_size(k)];
    const Real c = d.main[to_size(k + 1)];
    const Real determinant = a * c - b * b;
    return {(c * value.x - b * value.y) / determinant, (a * value.y - b * value.x) / determinant};
}

void naive_rows(Tile<Real> tile, const Diagonal &d)
{
    Index k = 0;
    for (const Index size : d.sizes)
    {
        for (Index i = 0; i < tile.rows(); ++i)
        {
            if (size == 1)
            {
                tile.at(i, k) = tile.at(i, k) / d.main[to_size(k)];
                continue;
            }
            const Pair pair = divided(d, k, {tile.at(i, k), tile.at(i, k + 1)});
            tile.at(i, k) = pair.x;
            tile.at(i, k + 1) = pair.y;
        }
        k += size;
    }
}

void naive_columns(Tile<Real> tile, const Diagonal &d)
{
    Index k = 0;
    for (const Index size : d.sizes)
    {
        for (Index c = 0; c < tile.columns(); ++c)
        {
            if (size == 1)
            {
                tile.at(k, c) = tile.at(k, c) / d.main[to_size(k)];
                continue;
            }
            const Pair pair = divided(d, k, {tile.at(k, c), tile.at(k + 1, c)});
            tile.at(k, c) = pair.x;
            tile.at(k + 1, c) = pair.y;
        }
        k += size;
    }
}

void naive_extend(Tile<const Real> child, Rows map, Tile<Real> parent)
{
    for (Index i = 0; i < child.rows(); ++i)
    {
        for (Index j = 0; j <= i; ++j)
        {
            const Index r = map[to_size(i)];
            const Index s = map[to_size(j)];
            if (r >= s)
            {
                parent.at(r, s) += child.at(i, j);
            }
            else
            {
                parent.at(s, r) += child.at(i, j);
            }
        }
    }
}

using Divide = void (Kernel::*)(Tile<Real>, const Diagonal &);
using NaiveDivide = void (*)(Tile<Real>, const Diagonal &);

void naive_gather(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    for (Index i = 0; i < to.rows(); ++i)
    {
        for (Index c = 0; c < to.columns(); ++c)
        {
            to.at(i, c) = from.at(rows[to_size(i)], c);
        }
    }
}

void naive_scatter(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    for (Index i = 0; i < from.rows(); ++i)
    {
        for (Index c = 0; c < from.columns(); ++c)
        {
            to.at(rows[to_size(i)], c) = from.at(i, c);
        }
    }
}

void naive_scatter_add(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    for (Index i = 0; i < from.rows(); ++i)
    {
        for (Index c = 0; c < from.columns(); ++c)
        {
            to.at(rows[to_size(i)], c) += from.at(i, c);
        }
    }
}

using Move = void (Kernel::*)(Tile<const Real>, Rows, Tile<Real>);
using NaiveMove = void (*)(Tile<const Real>, Rows, Tile<Real>);

class KernelTest : public testing::Test
{
  protected:
    void expect_product(const Product &product, Multiply multiply, NaiveMultiply naive);
    bool close(Real have, Real want) const { return tolerances_.approx_equal(have, want); }
    void expect_close(const Block &have, const Block &want) const;
    void expect_divided(Block tile, const Pivots &pivots, Divide divide, NaiveDivide naive);
    void expect_extended(const std::vector<Index> &map, Index n);
    void expect_moved(const std::vector<Index> &rows, Index n, Index columns);
    void expect_scattered(Rows rows, Index n, Index columns, Move move, NaiveMove naive);

    Native native_;
    Kernel &kernel_ = native_;
    Engine engine_{kSeed};

  private:
    Env env_;
    Tolerances tolerances_{Lookup(env_.options())};
};

void KernelTest::expect_product(const Product &product, Multiply multiply, NaiveMultiply naive)
{
    const Shape shape = product.target;
    Block target = drawn(engine_, shape);
    const Block l = drawn(engine_, {shape.rows, product.inner});
    const Block w = drawn(engine_, {shape.columns, product.inner});
    Block want = target;
    naive(inside(want), inside(l), inside(w));
    (kernel_.*multiply)(inside(target), inside(l), inside(w));
    expect_same(target, want);
}

void KernelTest::expect_close(const Block &have, const Block &want) const
{
    ASSERT_EQ(have.values().size(), want.values().size());
    for (std::size_t k = 0; k < have.values().size(); ++k)
    {
        EXPECT_TRUE(close(have.values()[k], want.values()[k]))
            << k << ": " << have.values()[k] << " against " << want.values()[k];
    }
}

void KernelTest::expect_divided(Block tile, const Pivots &pivots, Divide divide, NaiveDivide naive)
{
    Block want = tile;
    naive(inside(want), pivots.view());
    (kernel_.*divide)(inside(tile), pivots.view());
    if (ones_only(pivots.sizes))
    {
        expect_same(tile, want);
    }
    expect_close(tile, want);
}

void KernelTest::expect_extended(const std::vector<Index> &map, Index n)
{
    const Index c = static_cast<Index>(map.size());
    const Block child = drawn(engine_, {c, c});
    Block parent = drawn(engine_, {n, n});
    Block want = parent;
    naive_extend(inside(child), map, inside(want));
    kernel_.extend_add(inside(child), map, inside(parent));
    expect_same(parent, want);
}

void KernelTest::expect_moved(const std::vector<Index> &rows, Index n, Index columns)
{
    const Block from = drawn(engine_, {n, columns});
    Block gathered = drawn(engine_, {static_cast<Index>(rows.size()), columns});
    Block want = gathered;
    naive_gather(inside(from), rows, inside(want));
    kernel_.gather(inside(from), rows, inside(gathered));
    expect_same(gathered, want);
    expect_scattered(rows, n, columns, &Kernel::scatter, naive_scatter);
    expect_scattered(rows, n, columns, &Kernel::scatter_add, naive_scatter_add);
}

void KernelTest::expect_scattered(Rows rows, Index n, Index columns, Move move, NaiveMove naive)
{
    const Block from = drawn(engine_, {static_cast<Index>(rows.size()), columns});
    Block to = drawn(engine_, {n, columns});
    Block want = to;
    naive(inside(from), rows, inside(want));
    (kernel_.*move)(inside(from), rows, inside(to));
    expect_same(to, want);
}

}

TEST_F(KernelTest, Capabilities)
{
    const Kernel::Capabilities capabilities = kernel_.capabilities();
    EXPECT_TRUE(capabilities.invariant);
    EXPECT_TRUE(capabilities.repeatable);
}

TEST_F(KernelTest, Update)
{
    for (const Product &product : kProducts)
    {
        expect_product(product, &Kernel::update, naive_update);
    }
    expect_product(kWide, &Kernel::update, naive_update);
}

TEST_F(KernelTest, Schur)
{
    for (const Product &product : kProducts)
    {
        expect_product(product, &Kernel::schur, naive_schur);
    }
}

TEST_F(KernelTest, UpdateRefused)
{
    Block target(3, 2);
    Block l(3, 4);
    Block w(2, 4);
    Block short_l(2, 4);
    Block short_w(3, 4);
    Block thin_w(2, 3);
    EXPECT_EQ(refusal([&] { kernel_.update(tile_of(target), tile_of(short_l), tile_of(w)); }),
              "invalid argument: kernel: update: l rows are 2, not 3");
    EXPECT_EQ(refusal([&] { kernel_.update(tile_of(target), tile_of(l), tile_of(short_w)); }),
              "invalid argument: kernel: update: w rows are 3, not 2");
    EXPECT_EQ(refusal([&] { kernel_.update(tile_of(target), tile_of(l), tile_of(thin_w)); }),
              "invalid argument: kernel: update: w columns are 3, not 4");
}

TEST_F(KernelTest, SchurRefused)
{
    Block wide(2, 3);
    Block l(2, 1);
    Block w(3, 1);
    Block square(3, 3);
    Block short_l(2, 1);
    EXPECT_EQ(refusal([&] { kernel_.schur(tile_of(wide), tile_of(l), tile_of(w)); }),
              "invalid argument: kernel: schur: target rows are 2, below 3");
    EXPECT_EQ(refusal([&] { kernel_.schur(tile_of(square), tile_of(short_l), tile_of(w)); }),
              "invalid argument: kernel: schur: l rows are 2, not 3");
}

TEST_F(KernelTest, DivideRows)
{
    for (const std::vector<Index> &sizes : kSizes)
    {
        for (const Index count : kCounts)
        {
            const Pivots pivots = pivots_of(engine_, sizes);
            const Block tile = drawn(engine_, {count, order_of(sizes)});
            expect_divided(tile, pivots, &Kernel::divide_rows, naive_rows);
        }
    }
}

TEST_F(KernelTest, DivideColumns)
{
    for (const std::vector<Index> &sizes : kSizes)
    {
        for (const Index count : kCounts)
        {
            const Pivots pivots = pivots_of(engine_, sizes);
            const Block tile = drawn(engine_, {order_of(sizes), count});
            expect_divided(tile, pivots, &Kernel::divide_columns, naive_columns);
        }
    }
}

TEST_F(KernelTest, LargePivot)
{
    const std::vector<Real> main = {kLarge, kLarge};
    const std::vector<Real> below = {kCoupled, 0.0};
    const std::vector<Index> sizes = {2};
    const Diagonal d = {.main = main, .below = below, .sizes = sizes};
    Block tile(1, 2);
    tile.at(0, 0) = 2.0;
    tile.at(0, 1) = 3.0;
    Block plain = tile;
    naive_rows(tile_of(plain), d);
    kernel_.divide_rows(tile_of(tile), d);
    EXPECT_FALSE(std::isfinite(plain.at(0, 0)));
    EXPECT_TRUE(close(tile.at(0, 0) * kCoupled, 3.0));
    EXPECT_TRUE(close(tile.at(0, 1) * kCoupled, 2.0));
}

TEST_F(KernelTest, DivideRefused)
{
    Block tile(2, 3);
    const std::vector<Real> three = {1.0, 2.0, 3.0};
    const std::vector<Real> two = {1.0, 2.0};
    const std::vector<Index> ones = {1, 1, 1};
    const std::vector<Index> large = {1, 3};
    const std::vector<Index> none = {0, 1, 2};
    const std::vector<Index> negative = {-1, 2, 2};
    const std::vector<Index> long_sizes = {2, 2};
    const std::vector<Index> short_sizes = {1, 1};
    const auto divide = [&](const Diagonal &d) { kernel_.divide_rows(tile_of(tile), d); };
    EXPECT_EQ(refusal([&] { divide({.main = two, .below = three, .sizes = ones}); }),
              "invalid argument: kernel: divide_rows: diagonal entries are 2, not 3");
    EXPECT_EQ(refusal([&] { divide({.main = three, .below = two, .sizes = ones}); }),
              "invalid argument: kernel: divide_rows: below entries are 2, not 3");
    EXPECT_EQ(refusal([&] { divide({.main = three, .below = three, .sizes = large}); }),
              "invalid argument: kernel: divide_rows: pivot size is 3, not 1 or 2");
    EXPECT_EQ(refusal([&] { divide({.main = three, .below = three, .sizes = none}); }),
              "invalid argument: kernel: divide_rows: pivot size is 0, not 1 or 2");
    EXPECT_EQ(refusal([&] { divide({.main = three, .below = three, .sizes = negative}); }),
              "invalid argument: kernel: divide_rows: pivot size is -1, not 1 or 2");
    EXPECT_EQ(refusal([&] { divide({.main = three, .below = three, .sizes = long_sizes}); }),
              "invalid argument: kernel: divide_rows: pivot sizes are 4, not 3");
    EXPECT_EQ(refusal([&] { divide({.main = three, .below = three, .sizes = short_sizes}); }),
              "invalid argument: kernel: divide_rows: pivot sizes are 2, not 3");
    const Diagonal pair = {.main = two,
                           .below = two,
                           .sizes = std::span<const Index>(ones).first(1)};
    EXPECT_EQ(refusal([&] { kernel_.divide_columns(tile_of(tile), pair); }),
              "invalid argument: kernel: divide_columns: pivot sizes are 1, not 2");
}

TEST_F(KernelTest, ExtendAdd)
{
    expect_extended({4, 1, 5}, 6);
    expect_extended({0, 2}, 3);
    expect_extended({}, 4);
    expect_extended({}, 0);
    expect_extended({2}, 3);
    expect_extended(shuffled(engine_, 7), 7);
}

TEST_F(KernelTest, ExtendRefused)
{
    Block child(2, 2);
    Block wide(2, 3);
    Block parent(4, 4);
    Block flat(4, 3);
    const std::vector<Index> map = {3, 1};
    const std::vector<Index> outside = {1, 4};
    const std::vector<Index> negative = {-1, 0};
    const std::vector<Index> single = {1};
    EXPECT_EQ(refusal([&] { kernel_.extend_add(tile_of(wide), map, tile_of(parent)); }),
              "invalid argument: kernel: extend_add: child columns are 3, not 2");
    EXPECT_EQ(refusal([&] { kernel_.extend_add(tile_of(child), map, tile_of(flat)); }),
              "invalid argument: kernel: extend_add: parent columns are 3, not 4");
    EXPECT_EQ(refusal([&] { kernel_.extend_add(tile_of(child), single, tile_of(parent)); }),
              "invalid argument: kernel: extend_add: map entries are 1, not 2");
    EXPECT_EQ(refusal([&] { kernel_.extend_add(tile_of(child), outside, tile_of(parent)); }),
              "invalid argument: kernel: extend_add: row 4 is outside 4 rows");
    EXPECT_EQ(refusal([&] { kernel_.extend_add(tile_of(child), negative, tile_of(parent)); }),
              "invalid argument: kernel: extend_add: row -1 is outside 4 rows");
}

TEST_F(KernelTest, GatherScatter)
{
    expect_moved({3, 0, 4}, 5, 3);
    expect_moved({2, 0, 2}, 3, 2);
    expect_moved({1}, 2, 1);
    expect_moved({}, 3, 2);
    expect_moved({2, 0}, 3, 0);
    expect_moved(shuffled(engine_, 6), 6, 4);
}

TEST_F(KernelTest, AddOrder)
{
    Block from(2, 1);
    from.at(0, 0) = -1.0;
    from.at(1, 0) = 0x1p-60;
    Block to(1, 1);
    to.at(0, 0) = 1.0;
    Block want = to;
    const std::vector<Index> rows = {0, 0};
    naive_scatter_add(tile_of(from), rows, tile_of(want));
    kernel_.scatter_add(tile_of(from), rows, tile_of(to));
    expect_same(to, want);
}

TEST_F(KernelTest, MoveRefused)
{
    Block tall(5, 2);
    Block short_block(2, 2);
    Block wide(2, 3);
    const std::vector<Index> rows = {4, 0};
    const std::vector<Index> outside = {4, 5};
    const std::vector<Index> negative = {0, -1};
    const std::vector<Index> single = {1};
    EXPECT_EQ(refusal([&] { kernel_.gather(tile_of(tall), single, tile_of(short_block)); }),
              "invalid argument: kernel: gather: rows are 1, not 2");
    EXPECT_EQ(refusal([&] { kernel_.gather(tile_of(tall), rows, tile_of(wide)); }),
              "invalid argument: kernel: gather: to columns are 3, not 2");
    EXPECT_EQ(refusal([&] { kernel_.gather(tile_of(tall), outside, tile_of(short_block)); }),
              "invalid argument: kernel: gather: row 5 is outside 5 rows");
    EXPECT_EQ(refusal([&] { kernel_.gather(tile_of(tall), negative, tile_of(short_block)); }),
              "invalid argument: kernel: gather: row -1 is outside 5 rows");
    EXPECT_EQ(refusal([&] { kernel_.scatter(tile_of(short_block), single, tile_of(tall)); }),
              "invalid argument: kernel: scatter: rows are 1, not 2");
    EXPECT_EQ(refusal([&] { kernel_.scatter(tile_of(wide), rows, tile_of(tall)); }),
              "invalid argument: kernel: scatter: to columns are 2, not 3");
    EXPECT_EQ(refusal([&] { kernel_.scatter(tile_of(short_block), outside, tile_of(tall)); }),
              "invalid argument: kernel: scatter: row 5 is outside 5 rows");
    EXPECT_EQ(refusal([&] { kernel_.scatter(tile_of(short_block), negative, tile_of(tall)); }),
              "invalid argument: kernel: scatter: row -1 is outside 5 rows");
    EXPECT_EQ(refusal([&] { kernel_.scatter_add(tile_of(short_block), single, tile_of(tall)); }),
              "invalid argument: kernel: scatter_add: rows are 1, not 2");
    EXPECT_EQ(refusal([&] { kernel_.scatter_add(tile_of(wide), rows, tile_of(tall)); }),
              "invalid argument: kernel: scatter_add: to columns are 2, not 3");
    EXPECT_EQ(refusal([&] { kernel_.scatter_add(tile_of(short_block), outside, tile_of(tall)); }),
              "invalid argument: kernel: scatter_add: row 5 is outside 5 rows");
    EXPECT_EQ(refusal([&] { kernel_.scatter_add(tile_of(short_block), negative, tile_of(tall)); }),
              "invalid argument: kernel: scatter_add: row -1 is outside 5 rows");
}
