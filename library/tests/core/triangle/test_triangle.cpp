#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/triangle/triangle.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <iterator>
#include <random>
#include <ranges>

using biyos::identical;
using biyos::Index;
using biyos::Offset;
using biyos::Real;
using biyos::triangle::Cell;
using biyos::triangle::cell_of;
using biyos::triangle::Cells;
using biyos::triangle::diagonal;
using biyos::triangle::kScale;
using biyos::triangle::n_cells;
using biyos::triangle::order_of;
using biyos::triangle::scaled;
using biyos::triangle::slot_of;
using biyos::triangle::unscaled;

namespace
{

static_assert(std::forward_iterator<Cells::Iterator>);
static_assert(std::ranges::forward_range<Cells>);

constexpr Cell kCorner{.row = 0, .column = 0};
constexpr Cell kSide{.row = 2, .column = 1};
constexpr Index kLargest = 70000;
constexpr int kDraws = 200000;

Real drawn(std::mt19937_64 &engine)
{
    std::uniform_real_distribution<Real> mantissa(-1.0, 1.0);
    std::uniform_int_distribution<int> exponent(-1000, 1000);
    return std::ldexp(mantissa(engine), exponent(engine));
}

}

TEST(TriangleTest, Counts)
{
    EXPECT_EQ(n_cells(0), 0);
    EXPECT_EQ(n_cells(1), 1);
    EXPECT_EQ(n_cells(2), 3);
    EXPECT_EQ(n_cells(3), 6);
    EXPECT_EQ(n_cells(kLargest), Offset{kLargest} * (kLargest + 1) / 2);
    for (Index order = 0; order < 50; ++order)
    {
        EXPECT_EQ(order_of(n_cells(order)), order);
    }
    EXPECT_EQ(order_of(4), 3);
    EXPECT_EQ(order_of(5), 3);
}

TEST(TriangleTest, Walk)
{
    for (Index order = 0; order < 9; ++order)
    {
        Offset slot = 0;
        for (const Cell cell : Cells(order))
        {
            EXPECT_GE(cell.row, cell.column);
            EXPECT_LT(cell.row, order);
            EXPECT_EQ(slot_of(order, cell), slot);
            EXPECT_EQ(cell_of(order, slot), cell) << order << " " << slot;
            ++slot;
        }
        EXPECT_EQ(slot, n_cells(order));
    }
}

TEST(TriangleTest, Columns)
{
    EXPECT_EQ(cell_of(3, 2), (Cell{.row = 2, .column = 0}));
    EXPECT_EQ(cell_of(3, 3), (Cell{.row = 1, .column = 1}));
    auto cell = std::ranges::next(Cells(3).begin(), 1);
    EXPECT_EQ(*cell, (Cell{.row = 1, .column = 0}));
    EXPECT_EQ(*++cell, (Cell{.row = 2, .column = 0}));
    EXPECT_EQ(*cell++, (Cell{.row = 2, .column = 0}));
    EXPECT_EQ(*cell, (Cell{.row = 1, .column = 1}));
    EXPECT_NE(Cells(3).begin(), std::ranges::next(Cells(3).begin(), 1));
    EXPECT_EQ(std::ranges::distance(Cells(4)), 10);
    EXPECT_EQ(slot_of(4, kSide), 5);
}

TEST(TriangleTest, Large)
{
    const Offset last = n_cells(kLargest) - 1;
    const Cell corner{.row = kLargest - 1, .column = kLargest - 1};
    EXPECT_EQ(slot_of(kLargest, corner), last);
    EXPECT_EQ(cell_of(kLargest, last), corner);
    const Cell bottom{.row = kLargest - 1, .column = 0};
    EXPECT_EQ(slot_of(kLargest, bottom), kLargest - 1);
    EXPECT_EQ(cell_of(kLargest, kLargest), (Cell{.row = 1, .column = 1}));
}

TEST(TriangleTest, Diagonal)
{
    EXPECT_TRUE(diagonal(kCorner));
    EXPECT_TRUE(diagonal(Cell{.row = 2, .column = 2}));
    EXPECT_FALSE(diagonal(kSide));
    EXPECT_FALSE(diagonal(Cell{.row = 1, .column = 2}));
}

TEST(TriangleTest, Scaling)
{
    EXPECT_TRUE(identical(scaled(kCorner, 3.0), 3.0));
    EXPECT_TRUE(identical(unscaled(kCorner, 3.0), 3.0));
    EXPECT_TRUE(identical(scaled(kSide, 3.0), 3.0 * kScale));
    EXPECT_TRUE(identical(unscaled(kSide, 3.0), 3.0 / kScale));
    EXPECT_TRUE(identical(unscaled(kSide, kScale), 1.0));
}

TEST(TriangleTest, RoundTrip)
{
    std::mt19937_64 engine(5);
    for (int k = 0; k < kDraws; ++k)
    {
        const Real value = drawn(engine);
        const Real stored = scaled(kSide, value);
        EXPECT_TRUE(identical(scaled(kSide, unscaled(kSide, stored)), stored)) << value;
    }
}
