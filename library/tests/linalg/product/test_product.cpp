#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/product/cells.hpp"
#include "linalg/product/product.hpp"
#include "linalg/product/walk.hpp"
#include "linalg/product/widths.hpp"
#include "linalg/sparse/block.hpp"
#include "tiles/naive.hpp"
#include "tiles/tiles.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::to_index;
using biyos::linalg::Block;
using biyos::linalg::Cells;
using biyos::linalg::height_of;
using biyos::linalg::Shape;
using biyos::linalg::subtract;
using biyos::linalg::usable;
using biyos::linalg::widest;
using biyos::test::drawn;
using biyos::test::Engine;
using biyos::test::expect_same;
using biyos::test::inside;
using biyos::test::naive_schur;
using biyos::test::naive_update;

constexpr std::uint64_t kSeed = 21;
constexpr Index kLMargin = 2;
constexpr Index kWMargin = 3;
constexpr Index kWidest = 5;
constexpr std::uint64_t kSparse = 7;

constexpr Index kTerms[] = {0, 1, 2, 3, 4, 7, 31, 32, 33, 64, 67};

constexpr Index kLong = 128;
constexpr Index kLongest = 192;
constexpr Index kBroad[] = {15, 16, 17, 63, 64, 65, 129};
constexpr Index kDeep[] = {31, 32, 33, 65};

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kSpecial[] = {kInfinity,
                             -kInfinity,
                             std::numeric_limits<Real>::quiet_NaN(),
                             std::numeric_limits<Real>::denorm_min(),
                             (std::numeric_limits<Real>::max)(),
                             0.0,
                             -0.0};

void spoil(Engine &engine, Block &block)
{
    for (Real &value : block.values())
    {
        if (engine() % kSparse == 0)
        {
            value = kSpecial[engine() % std::size(kSpecial)];
        }
    }
}

class ProductTest : public testing::Test
{
  protected:
    void expect_product(Shape shape, Index terms, bool spoiled = false)
    {
        Block start = drawn(engine, shape);
        Block l = drawn(engine, {shape.rows, terms}, kLMargin);
        Block w = drawn(engine, {shape.columns, terms}, kWMargin);
        if (spoiled)
        {
            spoil(engine, start);
            spoil(engine, l);
            spoil(engine, w);
        }
        SCOPED_TRACE(testing::Message()
                     << shape.rows << " x " << shape.columns << ", " << terms << " terms");
        expect_widths(start, l, w, false);
        if (shape.rows >= shape.columns)
        {
            expect_widths(start, l, w, true);
        }
    }

    Engine engine{kSeed};

    Index largest() const { return to_index(height_of(widest().two)); }

  private:
    void expect_widths(const Block &start, const Block &l, const Block &w, bool lower)
    {
        Block want = start;
        const auto naive = lower ? naive_schur : naive_update;
        naive(inside(want), inside(l, kLMargin), inside(w, kWMargin));
        for (const Cells *const cells : usable())
        {
            Block have = start;
            subtract(*cells,
                     {.target = inside(have),
                      .l = inside(l, kLMargin),
                      .w = inside(w, kWMargin),
                      .lower = lower});
            SCOPED_TRACE(testing::Message() << "height " << height_of(cells->two));
            expect_same(have, want);
        }
    }
};

TEST_F(ProductTest, Sizes)
{
    for (Index rows = 0; rows <= 2 * largest() + 1; ++rows)
    {
        for (Index columns = 0; columns <= kWidest; ++columns)
        {
            for (const Index terms : kTerms)
            {
                expect_product({rows, columns}, terms);
            }
        }
    }
}

TEST_F(ProductTest, Large)
{
    for (const Index from : {kLong, kLongest})
    {
        for (Index rows = from; rows <= from + largest() + 1; ++rows)
        {
            for (const Index columns : kBroad)
            {
                expect_product({rows, columns}, kDeep[engine() % std::size(kDeep)]);
            }
        }
    }
}

TEST_F(ProductTest, Special)
{
    for (Index rows = 1; rows <= 2 * largest() + 1; ++rows)
    {
        for (const Index terms : kTerms)
        {
            expect_product({rows, kWidest}, terms, true);
        }
    }
    for (const Index columns : kBroad)
    {
        for (const Index terms : kDeep)
        {
            expect_product({kLongest + 1, columns}, terms, true);
        }
    }
}

}
