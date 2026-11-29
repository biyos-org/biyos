#include "core/numbers.hpp"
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

namespace
{

using biyos::Bits;
using biyos::Index;
using biyos::Real;
using biyos::linalg::Block;
using biyos::linalg::Kernel;
using biyos::linalg::Native;
using biyos::linalg::Shape;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::test::Engine;
using biyos::test::refusal;

constexpr std::uint64_t kSeed = 8;
constexpr Index kMargin = 1;
constexpr int kMantissa = 52;
constexpr int kDropped = 11;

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

Real uniform(Engine &engine)
{
    return std::ldexp(static_cast<Real>(engine() >> kDropped), -kMantissa) - 1.0;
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

class KernelTest : public testing::Test
{
  protected:
    void expect_product(const Product &product, Multiply multiply, NaiveMultiply naive);

    Native native_;
    Kernel &kernel_ = native_;
    Engine engine_{kSeed};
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
