#include "linalg/symbolic/statistics.hpp"

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::Node;
using biyos::linalg::symbolic::Slack;
using biyos::linalg::symbolic::slack_of;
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

TEST(StatisticTest, Slack)
{
    const Statistics statistics = statistics_of(kNodes, std::vector<Index>{4, 3, 3, 2, 1}, 30);
    const Slack quarter = slack_of(statistics, 0.25);
    EXPECT_EQ(quarter.stored, Offset{4});
    EXPECT_EQ(quarter.stack, Offset{8});
    EXPECT_EQ(quarter.front, 1);
    const Slack none = slack_of(statistics, 0.0);
    EXPECT_EQ(none.stored, Offset{0});
    EXPECT_EQ(none.stack, Offset{0});
    EXPECT_EQ(none.front, 0);
}

TEST(StatisticTest, Saturated)
{
    const Statistics statistics = statistics_of(kNodes, std::vector<Index>{4, 3, 3, 2, 1}, 30);
    const Slack huge = slack_of(statistics, 1e300);
    EXPECT_EQ(huge.stored, kMost);
    EXPECT_EQ(huge.stack, kMost);
    EXPECT_EQ(huge.front, kLargest);
    EXPECT_EQ(slack_of(statistics, 8e8).front, kLargest);
    constexpr Index kWide = 3'100'000;
    const Node wide{.start = 0, .stop = kWide, .front = kWide, .parent = kRoot};
    EXPECT_EQ(statistics_of({&wide, 1}, {}, 0).flops, kMost);
    constexpr Index kHalf = 2'500'000;
    const Node half{.start = 0, .stop = kHalf, .front = kHalf, .parent = kRoot};
    EXPECT_EQ(statistics_of(std::vector<Node>{half, half}, {}, 0).flops, kMost);
}
