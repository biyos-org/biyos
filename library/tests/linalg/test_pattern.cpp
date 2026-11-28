#include "linalg/sparse/pattern.hpp"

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
using biyos::linalg::Pattern;
using biyos::test::held;
using biyos::test::refusal;

std::string refused(Index n, std::vector<Offset> starts, std::vector<Index> rows)
{
    return refusal([&] { Pattern(n, starts, rows); });
}

}

TEST(PatternTest, Columns)
{
    const Pattern pattern(4, {0, 3, 4, 6, 7}, {0, 1, 3, 1, 2, 3, 3});
    EXPECT_EQ(pattern.size(), 4);
    EXPECT_EQ(pattern.entries(), 7);
    EXPECT_EQ(held(pattern.column(0)), (std::vector<Index>{0, 1, 3}));
    EXPECT_EQ(held(pattern.column(1)), (std::vector<Index>{1}));
    EXPECT_EQ(held(pattern.column(2)), (std::vector<Index>{2, 3}));
    EXPECT_EQ(held(pattern.column(3)), (std::vector<Index>{3}));
    EXPECT_EQ(held(pattern.rows()), (std::vector<Index>{0, 1, 3, 1, 2, 3, 3}));
    EXPECT_EQ(held(pattern.starts()), (std::vector<Offset>{0, 3, 4, 6, 7}));
}

TEST(PatternTest, Empty)
{
    const Pattern pattern(0, {0}, {});
    EXPECT_EQ(pattern.size(), 0);
    EXPECT_EQ(pattern.entries(), 0);
    EXPECT_TRUE(pattern.rows().empty());
}

TEST(PatternTest, MissingDiagonal)
{
    EXPECT_EQ(refused(3, {0, 1, 2, 3}, {0, 2, 2}), "invalid argument: column 1: missing diagonal");
    EXPECT_EQ(refused(2, {0, 1, 1}, {0}), "invalid argument: column 1: missing diagonal");
    EXPECT_EQ(refused(2, {0, 0, 2}, {1, 1}), "invalid argument: column 0: missing diagonal");
}

TEST(PatternTest, UnsortedRows)
{
    EXPECT_EQ(refused(4, {0, 3, 4, 5, 6}, {0, 3, 2, 1, 2, 3}),
              "invalid argument: column 0: unsorted rows");
    EXPECT_EQ(refused(3, {0, 2, 3, 4}, {1, 0, 1, 2}), "invalid argument: column 0: unsorted rows");
}

TEST(PatternTest, UpperEntry)
{
    EXPECT_EQ(refused(3, {0, 1, 3, 4}, {0, 0, 1, 2}),
              "invalid argument: column 1: upper entry in row 0");
    EXPECT_EQ(refused(3, {0, 1, 2, 4}, {0, 1, 2, 1}),
              "invalid argument: column 2: upper entry in row 1");
}

TEST(PatternTest, RepeatedRow)
{
    EXPECT_EQ(refused(3, {0, 3, 4, 5}, {0, 2, 2, 1, 2}),
              "invalid argument: column 0: repeated row 2");
    EXPECT_EQ(refused(2, {0, 2, 3}, {0, 0, 1}), "invalid argument: column 0: repeated row 0");
}

TEST(PatternTest, RowRange)
{
    EXPECT_EQ(refused(2, {0, 2, 3}, {0, 2, 1}), "invalid argument: column 0: row 2 out of range");
    EXPECT_EQ(refused(2, {0, 1, 2}, {0, -1}), "invalid argument: column 1: row -1 out of range");
}

TEST(PatternTest, Surplus)
{
    EXPECT_EQ(refused(1, {0, 1, 2}, {0, 1}),
              "invalid argument: pattern: 3 column starts for size 1");
    EXPECT_EQ(refused(2, {0, 1, 2}, {0, 1, 1}),
              "invalid argument: pattern: column starts end at 2 for 3 rows");
}

TEST(PatternTest, Starts)
{
    EXPECT_EQ(refused(-1, {0}, {}), "invalid argument: pattern: size -1 is negative");
    EXPECT_EQ(refused(2, {0, 1}, {0}), "invalid argument: pattern: 2 column starts for size 2");
    EXPECT_EQ(refused(0, {}, {}), "invalid argument: pattern: 0 column starts for size 0");
    EXPECT_EQ(refused(1, {1, 1}, {0}), "invalid argument: pattern: first column start is not zero");
    EXPECT_EQ(refused(2, {0, 2, 1}, {0, 1}), "invalid argument: column 1: ends before it starts");
    EXPECT_EQ(refused(2, {0, 1, 3}, {0, 1}),
              "invalid argument: pattern: column starts end at 3 for 2 rows");
}
