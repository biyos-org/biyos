#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/product/cells.hpp"
#include "linalg/product/product.hpp"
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
using biyos::linalg::kBaseCells;
using biyos::linalg::Shape;
using biyos::linalg::subtract;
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
        Block start = drawn(engine_, shape);
        Block l = drawn(engine_, {shape.rows, terms}, kLMargin);
        Block w = drawn(engine_, {shape.columns, terms}, kWMargin);
        if (spoiled)
        {
            spoil(engine_, start);
            spoil(engine_, l);
            spoil(engine_, w);
        }
        SCOPED_TRACE(testing::Message()
                     << shape.rows << " x " << shape.columns << ", " << terms << " terms");
        expect_part(start, l, w, false);
        if (shape.rows >= shape.columns)
        {
            expect_part(start, l, w, true);
        }
    }

    Index largest() const { return to_index(std::size_t{1} << (kBaseCells.two.size() - 1)); }

  private:
    void expect_part(const Block &start, const Block &l, const Block &w, bool lower)
    {
        Block want = start;
        Block have = start;
        const auto naive = lower ? naive_schur : naive_update;
        naive(inside(want), inside(l, kLMargin), inside(w, kWMargin));
        subtract(kBaseCells,
                 {.target = inside(have),
                  .l = inside(l, kLMargin),
                  .w = inside(w, kWMargin),
                  .lower = lower});
        expect_same(have, want);
    }

    Engine engine_{kSeed};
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

TEST_F(ProductTest, Special)
{
    for (Index rows = 1; rows <= 2 * largest() + 1; ++rows)
    {
        for (const Index terms : kTerms)
        {
            expect_product({rows, kWidest}, terms, true);
        }
    }
}

}
