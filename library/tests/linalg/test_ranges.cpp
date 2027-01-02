#include "linalg/sparse/ranges.hpp"

#include "core/numbers.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::most_lanes;
using biyos::linalg::Range;
using biyos::linalg::range_of;

constexpr Offset kShare = Offset{1} << 18;

void expect_covered(const std::vector<Offset> &starts, std::size_t parts)
{
    Index next = 0;
    for (std::size_t part = 0; part < parts; ++part)
    {
        const Range range = range_of(starts, part, parts);
        EXPECT_EQ(range.first, next);
        EXPECT_LE(range.first, range.last);
        next = range.last;
    }
    EXPECT_EQ(next, to_index(starts.size() - 1));
}

std::vector<Offset> triangle(Index size)
{
    std::vector<Offset> starts{0};
    for (Index j = 0; j < size; ++j)
    {
        starts.push_back(starts.back() + size - j);
    }
    return starts;
}

}

TEST(RangeTest, Covered)
{
    for (const std::size_t parts : std::array<std::size_t, 5>{1, 2, 3, 7, 50})
    {
        expect_covered(triangle(20), parts);
        expect_covered({0}, parts);
        expect_covered({0, 0, 0}, parts);
        expect_covered({0, 0, 5, 5, 5, 9, 9}, parts);
    }
}

TEST(RangeTest, EqualEntries)
{
    constexpr Index kSize = 1000;
    constexpr std::size_t kParts = 8;
    const std::vector<Offset> starts = triangle(kSize);
    for (std::size_t part = 0; part < kParts; ++part)
    {
        const Range range = range_of(starts, part, kParts);
        const Offset entries = starts[to_size(range.last)] - starts[to_size(range.first)];
        EXPECT_LE(std::abs(entries - starts.back() / Offset{kParts}), kSize);
    }
}

TEST(RangeTest, MostLanes)
{
    EXPECT_EQ(most_lanes(0, 0), 1U);
    EXPECT_EQ(most_lanes(0, 2 * kShare - 1), 1U);
    EXPECT_EQ(most_lanes(0, 2 * kShare), 2U);
    EXPECT_EQ(most_lanes(1 << 18, 50 * kShare - 1), 1U);
    EXPECT_EQ(most_lanes(1 << 18, 50 * kShare), 2U);
    EXPECT_EQ(most_lanes(1 << 18, 200 * kShare), 8U);
}
