#include "core/numbers.hpp"
#include "linalg/lu/elimination/segments.hpp"

#include <gtest/gtest.h>

#include <span>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::linalg::lu::Segments;

constexpr Index kLines = 4;
constexpr Offset kCapacity = 40;

void fill(Segments<Index> &segments, Index s, Index first)
{
    ASSERT_TRUE(segments.reserve(s, kLines));
    for (Index k = 0; k < kLines; ++k)
    {
        segments.append(s, first + k);
    }
}

std::vector<Index> entries_of(const Segments<Index> &segments, Index s)
{
    const std::span<const Index> entries = segments.at<Index>(s);
    return {entries.begin(), entries.end()};
}

TEST(SegmentsTest, Full)
{
    Segments<Index> segments;
    segments.reset(kLines, kCapacity);
    segments.open(0, 1);
    segments.open(1, 1);
    fill(segments, 0, 0);
    fill(segments, 1, 10);
    EXPECT_EQ(entries_of(segments, 0), (std::vector<Index>{0, 1, 2, 3}));
    EXPECT_EQ(entries_of(segments, 1), (std::vector<Index>{10, 11, 12, 13}));
}

}
