#include "linalg/sparse/columns.hpp"

#include "core/numbers.hpp"
#include "held.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::Real;
using biyos::linalg::Columns;
using biyos::linalg::multiply;
using biyos::linalg::multiply_both;
using biyos::linalg::multiply_transposed;
using biyos::test::held;
using biyos::test::refusal;

const Columns kColumns(3, {0, 2, 2, 4}, {0, 2, 1, 2});
const std::vector<Real> kValues{2.0, -1.0, 3.0, 0.5};

std::string refused(Index height, std::vector<Offset> starts, std::vector<Index> rows)
{
    return refusal([&] { Columns(height, starts, rows); });
}

}

TEST(ColumnTest, Shape)
{
    EXPECT_EQ(kColumns.height(), 3);
    EXPECT_EQ(kColumns.width(), 3);
    EXPECT_EQ(kColumns.entries(), 4);
    EXPECT_EQ(held(kColumns.starts()), (std::vector<Offset>{0, 2, 2, 4}));
    EXPECT_EQ(held(kColumns.rows()), (std::vector<Index>{0, 2, 1, 2}));
    EXPECT_EQ(held(kColumns.column(0)), (std::vector<Index>{0, 2}));
    EXPECT_TRUE(kColumns.column(1).empty());
    EXPECT_EQ(held(kColumns.column(2)), (std::vector<Index>{1, 2}));
}

TEST(ColumnTest, Starts)
{
    EXPECT_EQ(refused(1, {}, {}), "invalid argument: columns: no column starts");
    EXPECT_EQ(refused(1, {1, 1}, {0}), "invalid argument: columns: first column start is not zero");
    EXPECT_EQ(refused(2, {0, 2, 1}, {0, 1}), "invalid argument: column 1: ends before it starts");
    EXPECT_EQ(refused(2, {0, 1, 2}, {0}),
              "invalid argument: columns: column starts end at 2 for 1 rows");
}

TEST(ColumnTest, Height)
{
    EXPECT_EQ(refused(-1, {0}, {}), "invalid argument: columns: height -1 is negative");
}

TEST(ColumnTest, RowRange)
{
    EXPECT_EQ(refused(2, {0, 1, 2}, {0, 2}), "invalid argument: column 1: row 2 out of range");
    EXPECT_EQ(refused(2, {0, 1}, {-1}), "invalid argument: column 0: row -1 out of range");
    EXPECT_EQ(refused(0, {0, 1}, {0}), "invalid argument: column 0: row 0 out of range");
}

TEST(ColumnTest, Multiply)
{
    std::vector<Real> y{9.0, 9.0, 9.0};
    multiply(kColumns, kValues, std::vector<Real>{1.0, 7.0, -2.0}, y);
    EXPECT_EQ(y, (std::vector<Real>{2.0, -6.0, -2.0}));
}

TEST(ColumnTest, Transposed)
{
    std::vector<Real> y{9.0, 9.0, 9.0};
    multiply_transposed(kColumns, kValues, std::vector<Real>{1.0, 4.0, -2.0}, y);
    EXPECT_EQ(y, (std::vector<Real>{4.0, 0.0, 11.0}));
}

TEST(ColumnTest, Both)
{
    const std::vector<Real> x{1.0, 7.0, -2.0};
    const std::vector<Real> z{1.0, 4.0, -2.0};
    std::vector<Real> y(3, 9.0);
    std::vector<Real> y_sizes(3, 9.0);
    std::vector<Real> w(3, 9.0);
    std::vector<Real> w_sizes(3, 9.0);
    multiply_both(kColumns,
                  kValues,
                  x,
                  z,
                  {.values = y, .magnitudes = y_sizes},
                  {.values = w, .magnitudes = w_sizes});
    EXPECT_EQ(y, (std::vector<Real>{2.0, -6.0, -2.0}));
    EXPECT_EQ(y_sizes, (std::vector<Real>{2.0, 6.0, 2.0}));
    EXPECT_EQ(w, (std::vector<Real>{4.0, 0.0, 11.0}));
    EXPECT_EQ(w_sizes, (std::vector<Real>{4.0, 0.0, 13.0}));
}

TEST(ColumnTest, Empty)
{
    const Columns empty(2, {0}, {});
    EXPECT_EQ(empty.width(), 0);
    std::vector<Real> y{5.0, 5.0};
    multiply(empty, {}, {}, y);
    EXPECT_EQ(y, (std::vector<Real>{0.0, 0.0}));
    std::vector<Real> none;
    multiply_transposed(empty, {}, std::vector<Real>{1.0, 2.0}, none);
    EXPECT_TRUE(none.empty());
}
