#include "linalg/product/absorb.hpp"

#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/product/cells.hpp"
#include "linalg/product/widths.hpp"
#include "linalg/sparse/block.hpp"
#include "tiles/sources.hpp"
#include "tiles/tiles.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::to_index;
using biyos::linalg::absorb;
using biyos::linalg::Block;
using biyos::linalg::Cells;
using biyos::linalg::Factored;
using biyos::linalg::Shape;
using biyos::linalg::Tile;
using biyos::linalg::usable;
using biyos::linalg::widest;
using biyos::test::drawn;
using biyos::test::Engine;
using biyos::test::expect_same;
using biyos::test::inside;
using biyos::test::mixed;
using biyos::test::run_of;
using biyos::test::scattered;
using biyos::test::Source;
using biyos::test::source_of;
using biyos::test::views_of;

constexpr std::uint64_t kSeed = 27;
constexpr Index kOrder = 180;
constexpr Index kWidths[] = {1, 7, 32, 64, 100};

class AbsorbTest : public testing::Test
{
  protected:
    AbsorbTest()
    {
        for (const Index pivots : {1, 2, 5, 23, 60})
        {
            sources_.push_back(source_of(engine_, mixed(pivots), scattered(engine_, 90, kOrder)));
            sources_.push_back(source_of(engine_, mixed(pivots), run_of(3 * pivots / 2, 85)));
        }
        sources_.push_back(source_of(engine_, mixed(3), {5}));
        sources_.push_back(source_of(engine_, mixed(3), {}));
        sources_.push_back(source_of(engine_, {}, run_of(0, 9)));
    }

    Block absorbed(const Cells &cells, const Block &start, Index width) const
    {
        const std::vector<Factored> views = views_of(sources_);
        Block block = start;
        const Tile<Real> target = inside(block);
        for (Index first = 0; first < target.columns(); first += width)
        {
            absorb(cells,
                   {.target = target,
                    .sources = views,
                    .places = places_,
                    .first = first,
                    .last = (std::min)(first + width, target.columns())});
        }
        return block;
    }

    void expect_strips(Shape shape)
    {
        const Block start = drawn(engine_, shape);
        const Block want = absorbed(widest(), start, shape.columns);
        for (const Index width : kWidths)
        {
            SCOPED_TRACE(testing::Message() << "strips of " << width);
            expect_same(absorbed(widest(), start, width), want);
        }
        for (const Cells *const cells : usable())
        {
            SCOPED_TRACE(testing::Message() << "height " << cells->two.size());
            expect_same(absorbed(*cells, start, shape.columns), want);
        }
    }

  private:
    Engine engine_{kSeed};
    std::vector<Index> places_ = run_of(0, kOrder);
    std::vector<Source> sources_;
};

TEST_F(AbsorbTest, Square)
{
    expect_strips({kOrder, kOrder});
}

TEST_F(AbsorbTest, Panel)
{
    expect_strips({kOrder, 75});
}

}
