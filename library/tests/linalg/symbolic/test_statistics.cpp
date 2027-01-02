#include "linalg/symbolic/statistics.hpp"

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::Node;
using biyos::linalg::symbolic::saturated_difference;
using biyos::linalg::symbolic::share_of;
using biyos::linalg::symbolic::Statistics;
using biyos::linalg::symbolic::statistics_of;

constexpr Offset kMost = (std::numeric_limits<Offset>::max)();
constexpr Index kLargest = (std::numeric_limits<Index>::max)();

const std::vector<Node> kNodes{{.start = 0, .stop = 2, .front = 4, .parent = 2},
                               {.start = 2, .stop = 3, .front = 3, .parent = 2},
                               {.start = 3, .stop = 5, .front = 2, .parent = kRoot}};

}

TEST(StatisticTest, Nodes)
{
    const std::vector<Index> counts{4, 3, 3, 2, 1};
    const Statistics statistics = statistics_of(kNodes, counts, 30);
    EXPECT_EQ(statistics.entries, Offset{13});
    EXPECT_EQ(statistics.stored, Offset{7 + 3 + 3});
    EXPECT_EQ(statistics.flops, Offset{15 + 8 + 8 + 3});
    EXPECT_EQ(statistics.supernodes, 3);
    EXPECT_EQ(statistics.front, 4);
    EXPECT_EQ(statistics.depth, 2);
    EXPECT_EQ(statistics.stack, Offset{30});
}

TEST(StatisticTest, Depth)
{
    const std::vector<Node> chain{{.start = 0, .stop = 1, .front = 2, .parent = 1},
                                  {.start = 1, .stop = 2, .front = 2, .parent = 2},
                                  {.start = 2, .stop = 3, .front = 1, .parent = kRoot},
                                  {.start = 3, .stop = 4, .front = 1, .parent = kRoot}};
    EXPECT_EQ(statistics_of(chain, std::vector<Index>{2, 2, 1, 1}, 0).depth, 3);
}

TEST(StatisticTest, Given)
{
    const std::vector<Index> counts{4, 3, 3, 2, 1};
    const Statistics given = statistics_of(kNodes, counts, 30, 7);
    const Statistics computed = statistics_of(kNodes, counts, 30);
    EXPECT_EQ(given.depth, 7);
    EXPECT_EQ(given.entries, computed.entries);
    EXPECT_EQ(given.stored, computed.stored);
    EXPECT_EQ(given.flops, computed.flops);
    EXPECT_EQ(given.supernodes, computed.supernodes);
    EXPECT_EQ(given.front, computed.front);
    EXPECT_EQ(given.stack, computed.stack);
}

TEST(StatisticTest, Empty)
{
    const Statistics statistics = statistics_of({}, {}, 0);
    EXPECT_EQ(statistics.entries, Offset{0});
    EXPECT_EQ(statistics.stored, Offset{0});
    EXPECT_EQ(statistics.flops, Offset{0});
    EXPECT_EQ(statistics.supernodes, 0);
    EXPECT_EQ(statistics.front, 0);
    EXPECT_EQ(statistics.depth, 0);
}

TEST(StatisticTest, Share)
{
    EXPECT_EQ(share_of(Offset{13}, 0.25), Offset{4});
    EXPECT_EQ(share_of(Offset{30}, 0.25), Offset{8});
    EXPECT_EQ(share_of(4, 0.25), 1);
    EXPECT_EQ(share_of(Offset{13}, 0.0), Offset{0});
    EXPECT_EQ(share_of(4, 0.0), 0);
}

TEST(StatisticTest, Difference)
{
    EXPECT_EQ(saturated_difference(30, 13), 17);
    EXPECT_EQ(saturated_difference(13, 30), 0);
    EXPECT_EQ(saturated_difference(kMost, kMost), 0);
}

TEST(StatisticTest, Saturated)
{
    EXPECT_EQ(share_of(Offset{13}, 1e300), kMost);
    EXPECT_EQ(share_of(4, 1e300), kLargest);
    EXPECT_EQ(share_of(4, 8e8), kLargest);
    constexpr Index kWide = 3'100'000;
    const Node wide{.start = 0, .stop = kWide, .front = kWide, .parent = kRoot};
    EXPECT_EQ(statistics_of({&wide, 1}, {}, 0).flops, kMost);
    constexpr Index kHalf = 2'500'000;
    const Node half{.start = 0, .stop = kHalf, .front = kHalf, .parent = kRoot};
    EXPECT_LT(statistics_of({&half, 1}, {}, 0).flops, kMost);
    EXPECT_EQ(statistics_of(std::vector<Node>{half, half}, {}, 0).flops, kMost);
}
