#include "contract.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "draws.hpp"
#include "environment.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/blas.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/product/absorb.hpp"
#include "linalg/sparse/block.hpp"
#include "refusal.hpp"
#include "tiles/front.hpp"
#include "tiles/naive.hpp"
#include "tiles/sources.hpp"
#include "tiles/tiles.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Option;
using biyos::Real;
using biyos::Tolerances;
using biyos::linalg::Blas;
using biyos::linalg::Block;
using biyos::linalg::Diagonal;
using biyos::linalg::Factored;
using biyos::linalg::Kernel;
using biyos::linalg::Native;
using biyos::linalg::Rows;
using biyos::linalg::Shape;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::test::assemble;
using biyos::test::drawn;
using biyos::test::eliminate;
using biyos::test::Engine;
using biyos::test::expect_same;
using biyos::test::inside;
using biyos::test::linalg_env;
using biyos::test::mixed;
using biyos::test::naive_absorb;
using biyos::test::naive_backward;
using biyos::test::naive_columns;
using biyos::test::naive_extend;
using biyos::test::naive_forward;
using biyos::test::naive_gather;
using biyos::test::naive_rows;
using biyos::test::naive_scatter;
using biyos::test::naive_scatter_add;
using biyos::test::naive_schur;
using biyos::test::naive_update;
using biyos::test::ones_only;
using biyos::test::order_of;
using biyos::test::packed_of;
using biyos::test::Pivots;
using biyos::test::pivots_of;
using biyos::test::refusal;
using biyos::test::registered;
using biyos::test::run_of;
using biyos::test::scattered;
using biyos::test::shuffled;
using biyos::test::Source;
using biyos::test::source_of;
using biyos::test::views_of;

constexpr std::uint64_t kSeed = 8;
constexpr Real kLarge = 1e200;
constexpr Real kCoupled = 1e300;
constexpr Index kLMargin = 2;
constexpr Index kWMargin = 3;
constexpr Index kBMargin = 3;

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
    {{150, 140}, 20},
    {{128, 128}, 3},
};

constexpr Product kWide = {{0, 3}, 2};

constexpr Index kLengths[] = {0, 1, 2, 3, 5, 9, 17};
constexpr Index kInners[] = {0, 1, 2, 3, 4, 5};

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

struct Triangle
{
    Index rows;
    Index pivots;
    Index columns;
};

constexpr Triangle kTriangles[] = {
    {5, 3, 2},
    {3, 3, 1},
    {0, 0, 2},
    {4, 0, 3},
    {4, 2, 0},
    {1, 1, 1},
    {7, 7, 3},
    {40, 36, 3},
};

constexpr Triangle kBlocked[] = {
    {64, 64, 1},
    {70, 64, 2},
    {65, 65, 2},
    {150, 128, 2},
    {150, 130, 1},
};

struct Run
{
    Index first;
    Index size;
};

std::vector<Index> runs_of(const std::vector<Run> &runs)
{
    std::vector<Index> map;
    for (const Run &run : runs)
    {
        for (Index i = 0; i < run.size; ++i)
        {
            map.push_back(run.first + i);
        }
    }
    return map;
}

void shrink(Block &block)
{
    const Real size = static_cast<Real>(block.rows());
    for (Real &value : block.values())
    {
        value /= size;
    }
}

constexpr Index kFront = 9;
constexpr Index kSolved = 3;

const std::vector<Index> kFrontSizes = {1, 2, 1, 2};
const std::vector<Index> kSolveSizes = {2, 1, 2, 1};

using Multiply = void (Kernel::*)(Tile<Real>, Tile<const Real>, Tile<const Real>);
using NaiveMultiply = void (*)(Tile<Real>, Tile<const Real>, Tile<const Real>);

using Divide = void (Kernel::*)(Tile<Real>, const Diagonal &);
using NaiveDivide = void (*)(Tile<Real>, const Diagonal &);

using Move = void (Kernel::*)(Tile<const Real>, Rows, Tile<Real>);
using NaiveMove = void (*)(Tile<const Real>, Rows, Tile<Real>);

struct Subject
{
    std::string_view name;
    std::unique_ptr<Kernel> (*make)();
    Kernel::Capabilities capabilities;
    bool exact;
};

std::unique_ptr<Kernel> make_native()
{
    return std::make_unique<Native>();
}

std::unique_ptr<Kernel> make_blas()
{
    return std::make_unique<Blas>(make_native());
}

const Subject kSubjects[] = {
    {.name = "native",
     .make = make_native,
     .capabilities = {.invariant = true, .repeatable = true, .certified = true},
     .exact = true},
    {.name = "blas",
     .make = make_blas,
     .capabilities = {.invariant = false, .repeatable = true, .certified = true},
     .exact = false},
};

std::string name_of(const testing::TestParamInfo<Subject> &info)
{
    return std::string(info.param.name);
}

class KernelTest : public testing::TestWithParam<Subject>
{
  protected:
    void expect_product(const Product &product, Multiply multiply, NaiveMultiply naive);
    bool close(Real have, Real want) const { return tolerances_.approx_equal(have, want); }
    void expect_close(const Block &have, const Block &want) const;
    void expect_match(const Block &have, const Block &want) const;
    void expect_divided(Block tile, const Pivots &pivots, Divide divide, NaiveDivide naive);
    void expect_extended(const std::vector<Index> &map, Index n);
    void expect_panel(const std::vector<Index> &map, Index columns, Shape parent);
    void expect_absorbed(const std::vector<Source> &sources, Rows places, Shape shape);
    void expect_moved(const std::vector<Index> &rows, Index n, Index columns);
    void expect_scattered(Rows rows, Index n, Index columns, Move move, NaiveMove naive);
    void expect_forward(const Triangle &triangle);
    void expect_backward(const Triangle &triangle);

    std::unique_ptr<Kernel> brick = GetParam().make();
    Kernel &kernel = *brick;
    Engine engine{kSeed};

  private:
    Env env_;
    Tolerances tolerances_{Lookup(env_.options())};
};

void KernelTest::expect_product(const Product &product, Multiply multiply, NaiveMultiply naive)
{
    const Shape shape = product.target;
    Block target = drawn(engine, shape);
    const Block l = drawn(engine, {shape.rows, product.inner}, kLMargin);
    const Block w = drawn(engine, {shape.columns, product.inner}, kWMargin);
    Block want = target;
    naive(inside(want), inside(l, kLMargin), inside(w, kWMargin));
    (kernel.*multiply)(inside(target), inside(l, kLMargin), inside(w, kWMargin));
    expect_match(target, want);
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

void KernelTest::expect_match(const Block &have, const Block &want) const
{
    if (GetParam().exact)
    {
        expect_same(have, want);
    }
    expect_close(have, want);
}

void KernelTest::expect_divided(Block tile, const Pivots &pivots, Divide divide, NaiveDivide naive)
{
    Block want = tile;
    naive(inside(want), pivots.view());
    (kernel.*divide)(inside(tile), pivots.view());
    if (ones_only(pivots.sizes))
    {
        expect_same(tile, want);
    }
    expect_close(tile, want);
}

void KernelTest::expect_extended(const std::vector<Index> &map, Index n)
{
    expect_panel(map, static_cast<Index>(map.size()), {n, n});
}

void KernelTest::expect_panel(const std::vector<Index> &map, Index columns, Shape parent)
{
    const Block child = drawn(engine, {static_cast<Index>(map.size()), columns});
    Block have = drawn(engine, parent);
    Block want = have;
    naive_extend(inside(child), map, inside(want));
    kernel.extend_add(inside(child), map, inside(have));
    expect_same(have, want);
}

void KernelTest::expect_absorbed(const std::vector<Source> &sources, Rows places, Shape shape)
{
    Block target = drawn(engine, shape);
    Block want = target;
    for (const Source &source : sources)
    {
        naive_absorb(inside(want), source.view(), places);
    }
    kernel.absorb(inside(target), views_of(sources), places);
    expect_close(target, want);
}

void KernelTest::expect_moved(const std::vector<Index> &rows, Index n, Index columns)
{
    const Block from = drawn(engine, {n, columns});
    Block gathered = drawn(engine, {static_cast<Index>(rows.size()), columns});
    Block want = gathered;
    naive_gather(inside(from), rows, inside(want));
    kernel.gather(inside(from), rows, inside(gathered));
    expect_same(gathered, want);
    expect_scattered(rows, n, columns, &Kernel::scatter, naive_scatter);
    expect_scattered(rows, n, columns, &Kernel::scatter_add, naive_scatter_add);
}

void KernelTest::expect_scattered(Rows rows, Index n, Index columns, Move move, NaiveMove naive)
{
    const Block from = drawn(engine, {static_cast<Index>(rows.size()), columns});
    Block to = drawn(engine, {n, columns});
    Block want = to;
    naive(inside(from), rows, inside(want));
    (kernel.*move)(inside(from), rows, inside(to));
    expect_same(to, want);
}

void KernelTest::expect_forward(const Triangle &triangle)
{
    const Block l = drawn(engine, {triangle.rows, triangle.pivots}, kLMargin);
    Block b = drawn(engine, {triangle.rows, triangle.columns}, kBMargin);
    Block want = b;
    naive_forward(inside(l, kLMargin), inside(want, kBMargin));
    kernel.forward(inside(l, kLMargin), inside(b, kBMargin));
    expect_match(b, want);
}

void KernelTest::expect_backward(const Triangle &triangle)
{
    Block l = drawn(engine, {triangle.rows, triangle.pivots}, kLMargin);
    shrink(l);
    Block b = drawn(engine, {triangle.rows, triangle.columns}, kBMargin);
    Block want = b;
    naive_backward(inside(l, kLMargin), inside(want, kBMargin));
    kernel.backward(inside(l, kLMargin), inside(b, kBMargin));
    expect_match(b, want);
}

}

INSTANTIATE_TEST_SUITE_P(Brick, KernelTest, testing::ValuesIn(kSubjects), name_of);

TEST_P(KernelTest, Capabilities)
{
    const Kernel::Capabilities have = kernel.capabilities();
    const Kernel::Capabilities want = GetParam().capabilities;
    EXPECT_EQ(have.invariant, want.invariant);
    EXPECT_EQ(have.repeatable, want.repeatable);
    EXPECT_EQ(have.certified, want.certified);
}

TEST_P(KernelTest, Update)
{
    for (const Product &product : kProducts)
    {
        expect_product(product, &Kernel::update, naive_update);
    }
    expect_product(kWide, &Kernel::update, naive_update);
}

TEST_P(KernelTest, Schur)
{
    for (const Product &product : kProducts)
    {
        expect_product(product, &Kernel::schur, naive_schur);
    }
}

TEST_P(KernelTest, Terms)
{
    for (const Index length : kLengths)
    {
        for (const Index inner : kInners)
        {
            const Product product{{length, length}, inner};
            expect_product(product, &Kernel::update, naive_update);
            expect_product(product, &Kernel::schur, naive_schur);
        }
    }
}

TEST_P(KernelTest, UpdateRefused)
{
    Block target(3, 2);
    Block l(3, 4);
    Block w(2, 4);
    Block short_l(2, 4);
    Block short_w(3, 4);
    Block thin_w(2, 3);
    EXPECT_EQ(refusal([&] { kernel.update(tile_of(target), tile_of(short_l), tile_of(w)); }),
              "invalid argument: kernel: update: l rows are 2, not 3");
    EXPECT_EQ(refusal([&] { kernel.update(tile_of(target), tile_of(l), tile_of(short_w)); }),
              "invalid argument: kernel: update: w rows are 3, not 2");
    EXPECT_EQ(refusal([&] { kernel.update(tile_of(target), tile_of(l), tile_of(thin_w)); }),
              "invalid argument: kernel: update: w columns are 3, not 4");
}

TEST_P(KernelTest, SchurRefused)
{
    Block wide(2, 3);
    Block l(2, 1);
    Block w(3, 1);
    Block square(3, 3);
    Block short_l(2, 1);
    EXPECT_EQ(refusal([&] { kernel.schur(tile_of(wide), tile_of(l), tile_of(w)); }),
              "invalid argument: kernel: schur: target rows are 2, below 3");
    EXPECT_EQ(refusal([&] { kernel.schur(tile_of(square), tile_of(short_l), tile_of(w)); }),
              "invalid argument: kernel: schur: l rows are 2, not 3");
}

TEST_P(KernelTest, DivideRows)
{
    for (const std::vector<Index> &sizes : kSizes)
    {
        for (const Index count : kCounts)
        {
            const Pivots pivots = pivots_of(engine, sizes);
            const Block tile = drawn(engine, {count, order_of(sizes)});
            expect_divided(tile, pivots, &Kernel::divide_rows, naive_rows);
        }
    }
}

TEST_P(KernelTest, DivideColumns)
{
    for (const std::vector<Index> &sizes : kSizes)
    {
        for (const Index count : kCounts)
        {
            const Pivots pivots = pivots_of(engine, sizes);
            const Block tile = drawn(engine, {order_of(sizes), count});
            expect_divided(tile, pivots, &Kernel::divide_columns, naive_columns);
        }
    }
}

TEST_P(KernelTest, LargePivot)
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
    kernel.divide_rows(tile_of(tile), d);
    EXPECT_FALSE(std::isfinite(plain.at(0, 0)));
    EXPECT_TRUE(close(tile.at(0, 0) * kCoupled, 3.0));
    EXPECT_TRUE(close(tile.at(0, 1) * kCoupled, 2.0));
}

TEST_P(KernelTest, DivideRefused)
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
    const auto divide = [&](const Diagonal &d) { kernel.divide_rows(tile_of(tile), d); };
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
    EXPECT_EQ(refusal([&] { kernel.divide_columns(tile_of(tile), pair); }),
              "invalid argument: kernel: divide_columns: pivot sizes are 1, not 2");
}

TEST_P(KernelTest, ExtendAdd)
{
    expect_extended({4, 1, 5}, 6);
    expect_extended({0, 2}, 3);
    expect_extended({}, 4);
    expect_extended({}, 0);
    expect_extended({2}, 3);
    expect_extended(shuffled(engine, 7), 7);
}

TEST_P(KernelTest, ExtendRuns)
{
    expect_extended(runs_of({{.first = 0, .size = 20}}), 20);
    expect_extended(runs_of({{.first = 3, .size = 20}}), 30);
    expect_extended(runs_of({{.first = 1, .size = 9}, {.first = 12, .size = 17}}), 30);
    expect_extended(runs_of({{.first = 12, .size = 17}, {.first = 1, .size = 9}}), 30);
    expect_extended(runs_of({{.first = 20, .size = 1}, {.first = 0, .size = 19}}), 24);
    expect_extended(runs_of({{.first = 0, .size = 7}, {.first = 9, .size = 7}}), 16);
}

TEST_P(KernelTest, ExtendPanel)
{
    expect_panel({4, 1, 5, 0}, 2, {6, 6});
    expect_panel({2, 3, 0, 1, 5, 7}, 2, {8, 4});
    expect_panel({2, 0, 1}, 1, {3, 3});
    expect_panel({1, 4, 6}, 0, {7, 2});
    expect_panel(runs_of({{.first = 4, .size = 8}, {.first = 0, .size = 9}}), 3, {20, 7});
    expect_panel(runs_of({{.first = 4, .size = 12}, {.first = 20, .size = 9}}), 5, {30, 9});
    expect_panel(runs_of({{.first = 0, .size = 16}}), 16, {20, 16});
}

TEST_P(KernelTest, ExtendRefused)
{
    Block child(2, 2);
    Block wide(2, 3);
    Block parent(4, 4);
    Block flat(4, 3);
    Block broad(3, 4);
    const std::vector<Index> map = {3, 1};
    const std::vector<Index> outside = {1, 4};
    const std::vector<Index> negative = {-1, 0};
    const std::vector<Index> single = {1};
    EXPECT_EQ(refusal([&] { kernel.extend_add(tile_of(wide), map, tile_of(parent)); }),
              "invalid argument: kernel: extend_add: child rows are 2, below 3");
    EXPECT_EQ(refusal([&] { kernel.extend_add(tile_of(child), map, tile_of(broad)); }),
              "invalid argument: kernel: extend_add: parent rows are 3, below 4");
    EXPECT_EQ(refusal([&] { kernel.extend_add(tile_of(child), map, tile_of(flat)); }),
              "invalid argument: kernel: extend_add: column 3 is outside 3 columns");
    EXPECT_EQ(refusal([&] { kernel.extend_add(tile_of(child), single, tile_of(parent)); }),
              "invalid argument: kernel: extend_add: map entries are 1, not 2");
    EXPECT_EQ(refusal([&] { kernel.extend_add(tile_of(child), outside, tile_of(parent)); }),
              "invalid argument: kernel: extend_add: row 4 is outside 4 rows");
    EXPECT_EQ(refusal([&] { kernel.extend_add(tile_of(child), negative, tile_of(parent)); }),
              "invalid argument: kernel: extend_add: row -1 is outside 4 rows");
}

TEST_P(KernelTest, Absorb)
{
    const std::vector<Index> places = run_of(0, 150);
    for (const Index pivots : {0, 1, 2, 5, 23, 60})
    {
        SCOPED_TRACE(pivots);
        const Source run = source_of(engine, mixed(pivots), run_of(3, 100));
        const Source loose = source_of(engine, mixed(pivots), scattered(engine, 90, 150));
        for (const Shape shape : {Shape{150, 150}, Shape{150, 40}, Shape{150, 1}, Shape{150, 0}})
        {
            expect_absorbed({run}, places, shape);
            expect_absorbed({loose}, places, shape);
            expect_absorbed({loose, run, loose}, places, shape);
        }
    }
    expect_absorbed({}, places, {4, 4});
    expect_absorbed({source_of(engine, mixed(4), {})}, places, {4, 4});
    expect_absorbed({source_of(engine, mixed(4), {3})}, places, {4, 4});
}

TEST_P(KernelTest, AbsorbPlaces)
{
    const std::vector<Index> places = {-1, 0, 7, 1, 2, 6, 9};
    const Source low = source_of(engine, mixed(3), {1, 3, 4, 5});
    const Source high = source_of(engine, mixed(3), {3, 2, 6});
    expect_absorbed({low, high}, places, {10, 10});
    expect_absorbed({low, high}, places, {10, 3});
}

TEST_P(KernelTest, AbsorbRefused)
{
    Block wide(2, 3);
    Block target(4, 3);
    const std::vector<Index> places = {0, 1, 3, 4, 2, -1};
    const Source source = source_of(engine, {1, 2}, {0, 1, 2});
    const auto refused = [&](const Factored &factored)
    { return refusal([&] { kernel.absorb(tile_of(target), {&factored, 1}, places); }); };
    const auto moved = [&](const std::vector<Index> &rows)
    {
        Factored factored = source.view();
        factored.rows = rows;
        return refused(factored);
    };
    EXPECT_EQ(refusal([&] { kernel.absorb(tile_of(wide), {}, places); }),
              "invalid argument: kernel: absorb: target rows are 2, below 3");
    EXPECT_EQ(moved({0, 1}), "invalid argument: kernel: absorb: l rows are 3, not 2");
    EXPECT_EQ(moved({0, 1, 6}), "invalid argument: kernel: absorb: row 6 is outside 6 rows");
    EXPECT_EQ(moved({-1, 1, 2}), "invalid argument: kernel: absorb: row -1 is outside 6 rows");
    EXPECT_EQ(moved({0, 1, 3}), "invalid argument: kernel: absorb: place 4 is outside 4 places");
    EXPECT_EQ(moved({0, 2, 4}), "invalid argument: kernel: absorb: place 2 follows 3");
    EXPECT_EQ(moved({0, 1, 1}), "invalid argument: kernel: absorb: place 1 follows 1");
    EXPECT_EQ(moved({5, 0, 1}), "invalid argument: kernel: absorb: place -1 is outside 4 places");
    Factored thin = source.view();
    thin.d.sizes = thin.d.sizes.first(1);
    EXPECT_EQ(refused(thin), "invalid argument: kernel: absorb: pivot sizes are 1, not 3");
    EXPECT_NO_THROW(kernel.absorb(tile_of(target), views_of({source}), places));
}

TEST_P(KernelTest, GatherScatter)
{
    expect_moved({3, 0, 4}, 5, 3);
    expect_moved({2, 0, 2}, 3, 2);
    expect_moved({1}, 2, 1);
    expect_moved({}, 3, 2);
    expect_moved({2, 0}, 3, 0);
    expect_moved(shuffled(engine, 6), 6, 4);
}

TEST_P(KernelTest, AddOrder)
{
    Block from(2, 1);
    from.at(0, 0) = -1.0;
    from.at(1, 0) = 0x1p-60;
    Block to(1, 1);
    to.at(0, 0) = 1.0;
    Block want = to;
    const std::vector<Index> rows = {0, 0};
    naive_scatter_add(tile_of(from), rows, tile_of(want));
    kernel.scatter_add(tile_of(from), rows, tile_of(to));
    expect_same(to, want);
}

TEST_P(KernelTest, MoveRefused)
{
    Block tall(5, 2);
    Block short_block(2, 2);
    Block wide(2, 3);
    const std::vector<Index> rows = {4, 0};
    const std::vector<Index> outside = {4, 5};
    const std::vector<Index> negative = {0, -1};
    const std::vector<Index> single = {1};
    EXPECT_EQ(refusal([&] { kernel.gather(tile_of(tall), single, tile_of(short_block)); }),
              "invalid argument: kernel: gather: rows are 1, not 2");
    EXPECT_EQ(refusal([&] { kernel.gather(tile_of(tall), rows, tile_of(wide)); }),
              "invalid argument: kernel: gather: to columns are 3, not 2");
    EXPECT_EQ(refusal([&] { kernel.gather(tile_of(tall), outside, tile_of(short_block)); }),
              "invalid argument: kernel: gather: row 5 is outside 5 rows");
    EXPECT_EQ(refusal([&] { kernel.gather(tile_of(tall), negative, tile_of(short_block)); }),
              "invalid argument: kernel: gather: row -1 is outside 5 rows");
    EXPECT_EQ(refusal([&] { kernel.scatter(tile_of(short_block), single, tile_of(tall)); }),
              "invalid argument: kernel: scatter: rows are 1, not 2");
    EXPECT_EQ(refusal([&] { kernel.scatter(tile_of(wide), rows, tile_of(tall)); }),
              "invalid argument: kernel: scatter: to columns are 2, not 3");
    EXPECT_EQ(refusal([&] { kernel.scatter(tile_of(short_block), outside, tile_of(tall)); }),
              "invalid argument: kernel: scatter: row 5 is outside 5 rows");
    EXPECT_EQ(refusal([&] { kernel.scatter(tile_of(short_block), negative, tile_of(tall)); }),
              "invalid argument: kernel: scatter: row -1 is outside 5 rows");
    EXPECT_EQ(refusal([&] { kernel.scatter_add(tile_of(short_block), single, tile_of(tall)); }),
              "invalid argument: kernel: scatter_add: rows are 1, not 2");
    EXPECT_EQ(refusal([&] { kernel.scatter_add(tile_of(wide), rows, tile_of(tall)); }),
              "invalid argument: kernel: scatter_add: to columns are 2, not 3");
    EXPECT_EQ(refusal([&] { kernel.scatter_add(tile_of(short_block), outside, tile_of(tall)); }),
              "invalid argument: kernel: scatter_add: row 5 is outside 5 rows");
    EXPECT_EQ(refusal([&] { kernel.scatter_add(tile_of(short_block), negative, tile_of(tall)); }),
              "invalid argument: kernel: scatter_add: row -1 is outside 5 rows");
}

TEST_P(KernelTest, Forward)
{
    for (const Triangle &triangle : kTriangles)
    {
        expect_forward(triangle);
    }
}

TEST_P(KernelTest, Backward)
{
    for (const Triangle &triangle : kTriangles)
    {
        expect_backward(triangle);
    }
    for (const Triangle &triangle : kBlocked)
    {
        expect_backward(triangle);
    }
}

TEST_P(KernelTest, SolveRefused)
{
    Block wide(2, 3);
    Block l(4, 2);
    Block b(3, 1);
    EXPECT_EQ(refusal([&] { kernel.forward(tile_of(wide), tile_of(b)); }),
              "invalid argument: kernel: forward: l rows are 2, below 3");
    EXPECT_EQ(refusal([&] { kernel.forward(tile_of(l), tile_of(b)); }),
              "invalid argument: kernel: forward: b rows are 3, not 4");
    EXPECT_EQ(refusal([&] { kernel.backward(tile_of(wide), tile_of(b)); }),
              "invalid argument: kernel: backward: l rows are 2, below 3");
    EXPECT_EQ(refusal([&] { kernel.backward(tile_of(l), tile_of(b)); }),
              "invalid argument: kernel: backward: b rows are 3, not 4");
}

TEST_P(KernelTest, Eliminate)
{
    const Pivots pivots = pivots_of(engine, kFrontSizes);
    const Block packed = packed_of(engine, pivots, kFront);
    Block a = drawn(engine, {kFront, kFront});
    assemble(inside(packed), pivots.view(), inside(a));
    const Block original = a;
    Block want = a;
    for (Index j = 0; j < kFront; ++j)
    {
        for (Index i = j; i < kFront; ++i)
        {
            inside(want).at(i, j) = inside(packed).at(i, j);
        }
    }
    const Pivots found = eliminate(kernel, inside(a), kFrontSizes);
    expect_close(a, want);
    Block rebuilt = a;
    assemble(inside(a), found.view(), inside(rebuilt));
    expect_close(rebuilt, original);
}

TEST_P(KernelTest, Solve)
{
    const Pivots pivots = pivots_of(engine, kSolveSizes);
    const Index p = order_of(kSolveSizes);
    const Block packed = packed_of(engine, pivots, p);
    Block a = drawn(engine, {p, p});
    assemble(inside(packed), pivots.view(), inside(a));
    const Block original = a;
    const Pivots found = eliminate(kernel, inside(a), kSolveSizes);
    const Block b = drawn(engine, {p, kSolved});
    Block x = b;
    kernel.forward(inside(a), inside(x));
    kernel.divide_columns(inside(x), found.view());
    kernel.backward(inside(a), inside(x));
    for (Index c = 0; c < kSolved; ++c)
    {
        for (Index i = 0; i < p; ++i)
        {
            Real sum = 0.0;
            for (Index k = 0; k < p; ++k)
            {
                sum += inside(original).at(i, k) * inside(x).at(k, c);
            }
            EXPECT_TRUE(close(sum, inside(b).at(i, c))) << i << ", " << c;
        }
    }
}

TEST(KernelRegistryTest, Listed)
{
    EXPECT_EQ((registered<Kernel, linalg_env>()), (std::vector<std::string>{"native", "blas"}));
}

TEST(KernelRegistryTest, Selected)
{
    const auto env = linalg_env();
    EXPECT_TRUE(env->registry().options<Kernel>("native").empty());
    const auto brick = env->registry().select<Kernel>(Lookup(env->options()));
    EXPECT_NE(dynamic_cast<Native *>(brick.get()), nullptr);
}

TEST(KernelRegistryTest, SelectedBlas)
{
    const auto env = linalg_env();
    env->options().set_string(Option::LinalgKernel, "blas");
    EXPECT_TRUE(env->registry().options<Kernel>("blas").empty());
    const auto brick = env->registry().select<Kernel>(Lookup(env->options()));
    EXPECT_NE(dynamic_cast<Blas *>(brick.get()), nullptr);
}

TEST(BlasTest, NoNative)
{
    EXPECT_EQ(refusal([] { Blas blas(nullptr); }),
              "invalid argument: kernel: blas: no native kernel");
}
