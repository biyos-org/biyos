#include "linalg/dense/interchange.hpp"

#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <bit>

namespace
{

using biyos::Bits;
using biyos::Index;
using biyos::Real;
using biyos::linalg::Block;
using biyos::linalg::interchange;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::test::dyadic;
using biyos::test::Engine;
using biyos::test::refusal;

constexpr Index kOrder = 5;
constexpr Real kUpper = -7.0;

Block symmetric(Engine &engine, Index n)
{
    Block full(n, n);
    for (Index j = 0; j < n; ++j)
    {
        for (Index i = j; i < n; ++i)
        {
            full.at(i, j) = dyadic(engine);
            full.at(j, i) = full.at(i, j);
        }
    }
    return full;
}

Block lower_of(const Block &full)
{
    Block lower(full.rows(), full.columns());
    for (Index j = 0; j < full.columns(); ++j)
    {
        for (Index i = 0; i < full.rows(); ++i)
        {
            lower.at(i, j) = i >= j ? full.at(i, j) : kUpper;
        }
    }
    return lower;
}

Index swapped(Index k, Index i, Index j)
{
    if (k == i)
    {
        return j;
    }
    return k == j ? i : k;
}

bool same(Real a, Real b)
{
    return std::bit_cast<Bits>(a) == std::bit_cast<Bits>(b);
}

void expect_interchanged(const Block &lower, const Block &full, Index i, Index j)
{
    for (Index c = 0; c < full.columns(); ++c)
    {
        for (Index r = 0; r < full.rows(); ++r)
        {
            const Real want = r >= c ? full.at(swapped(r, i, j), swapped(c, i, j)) : kUpper;
            EXPECT_TRUE(same(lower.at(r, c), want)) << i << " " << j << " at " << r << ", " << c;
        }
    }
}

}

TEST(InterchangeTest, Pairs)
{
    Engine engine(11);
    const Block full = symmetric(engine, kOrder);
    for (Index i = 0; i < kOrder; ++i)
    {
        for (Index j = 0; j < kOrder; ++j)
        {
            Block lower = lower_of(full);
            interchange(tile_of(lower), i, j);
            expect_interchanged(lower, full, i, j);
        }
    }
}

TEST(InterchangeTest, Strided)
{
    Engine engine(12);
    const Block full = symmetric(engine, kOrder);
    const Block lower = lower_of(full);
    const Block margin = symmetric(engine, kOrder + 2);
    Block wide = margin;
    const Tile<Real> inner = tile_of(wide).part(1, 1, {kOrder, kOrder});
    for (Index j = 0; j < kOrder; ++j)
    {
        for (Index i = 0; i < kOrder; ++i)
        {
            inner.at(i, j) = lower.at(i, j);
        }
    }
    interchange(inner, 3, 1);
    Block result(kOrder, kOrder);
    for (Index j = 0; j < kOrder + 2; ++j)
    {
        for (Index i = 0; i < kOrder + 2; ++i)
        {
            const bool outside = i == 0 || j == 0 || i > kOrder || j > kOrder;
            if (outside)
            {
                EXPECT_TRUE(same(wide.at(i, j), margin.at(i, j))) << i << ", " << j;
            }
            else
            {
                result.at(i - 1, j - 1) = wide.at(i, j);
            }
        }
    }
    expect_interchanged(result, full, 1, 3);
}

TEST(InterchangeTest, Refusals)
{
    Block wide(3, 4);
    Block square(3, 3);
    EXPECT_EQ(refusal([&] { interchange(tile_of(wide), 0, 1); }),
              "invalid argument: interchange: columns are 4, not 3");
    EXPECT_EQ(refusal([&] { interchange(tile_of(square), -1, 1); }),
              "invalid argument: interchange: index -1 is outside 3 rows");
    EXPECT_EQ(refusal([&] { interchange(tile_of(square), 0, 3); }),
              "invalid argument: interchange: index 3 is outside 3 rows");
}
