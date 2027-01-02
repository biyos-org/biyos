#include "linalg/climb/ladder.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "linalg/symbolic/merge.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <optional>

namespace
{

using biyos::Index;
using biyos::kLargestOffset;
using biyos::Offset;
using biyos::Real;
using biyos::linalg::Ladder;
using biyos::linalg::symbolic::Load;

constexpr Real kFirst = 0x1p-26;
constexpr Real kSecond = 0x1p-16;
constexpr Real kCeiling = 0x1p-6;
constexpr Real kReach = Ladder::kLimit * (kSecond / kFirst);
constexpr Offset kPlanned = 1000;
constexpr Offset kSide = 100;
constexpr int kPatience = 1000;

Ladder prepared()
{
    Ladder ladder;
    ladder.prepare({.factor = kPlanned, .side = kSide});
    return ladder;
}

Ladder overrun()
{
    Ladder ladder = prepared();
    ladder.weigh({.factor = ladder.price() + 1});
    return ladder;
}

void climb(Ladder &ladder, Offset work)
{
    ladder.climbed(work, true);
    ladder.serve(0, 0);
}

int climbs(Ladder &ladder, Offset work)
{
    int count = 0;
    while (ladder.dear() && count < kPatience)
    {
        climb(ladder, work);
        ++count;
    }
    return count;
}

int factors(Ladder &ladder, Offset work)
{
    int count = 0;
    while (!ladder.dear() && count < kPatience)
    {
        ladder.weigh({.factor = work});
        ladder.serve(0, 0);
        ++count;
    }
    return count;
}

TEST(LadderTest, First)
{
    EXPECT_EQ(Ladder::first(kCeiling), kFirst);
    EXPECT_EQ(Ladder::first(kFirst), std::nullopt);
    EXPECT_EQ(Ladder::first(0x1p-30), std::nullopt);
}

TEST(LadderTest, Next)
{
    Ladder ladder = prepared();
    EXPECT_EQ(ladder.advance(kFirst, 0.99 * kReach, kCeiling), kSecond);
    EXPECT_EQ(ladder.advance(kFirst, 1.01 * kReach, kCeiling), std::nullopt);
    EXPECT_EQ(ladder.advance(kFirst, std::nullopt, kCeiling), kSecond);
    EXPECT_EQ(ladder.advance(kSecond, Ladder::kLimit, kCeiling), std::nullopt);
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    EXPECT_EQ(ladder.advance(kFirst, nan, kCeiling), std::nullopt);
}

TEST(LadderTest, Fall)
{
    Ladder ladder = prepared();
    ladder.advance(kFirst, 1.0, kCeiling);
    ladder.advance(kSecond, 0.5, kCeiling);
    EXPECT_EQ(ladder.advance(kFirst, 1.0, kCeiling), std::nullopt);
    EXPECT_EQ(ladder.advance(kFirst, 1.9 * Ladder::kLimit, kCeiling), kSecond);
    ladder.climbed(kPlanned, true);
    EXPECT_EQ(ladder.advance(kFirst, 1.0, kCeiling), kSecond);
}

TEST(LadderTest, Blind)
{
    Ladder ladder = prepared();
    ladder.advance(kFirst, std::nullopt, kCeiling);
    ladder.advance(kSecond, 1.0, kCeiling);
    EXPECT_EQ(ladder.advance(kFirst, 0.99 * kReach, kCeiling), kSecond);
}

TEST(LadderTest, Corrections)
{
    EXPECT_EQ(Ladder::corrections(0.0), 0);
    EXPECT_EQ(Ladder::corrections(kFirst), 0);
    EXPECT_EQ(Ladder::corrections(2.0 * kFirst), 1);
    EXPECT_EQ(Ladder::corrections(1e-3), 2);
    EXPECT_EQ(Ladder::corrections(Ladder::kLimit), 3);
}

TEST(LadderTest, Dear)
{
    Ladder ladder = prepared();
    EXPECT_EQ(ladder.price(), 2 * kPlanned);
    EXPECT_FALSE(ladder.dear());
    ladder.weigh({.factor = ladder.price()});
    EXPECT_FALSE(ladder.dear());
    ladder.weigh({.factor = ladder.price() + 1});
    EXPECT_TRUE(ladder.dear());
    ladder.weigh({.factor = kPlanned});
    EXPECT_FALSE(ladder.dear());
}

TEST(LadderTest, Trusted)
{
    Ladder ladder = overrun();
    ladder.climbed(kPlanned, true);
    EXPECT_EQ(ladder.price(), 3 * kPlanned / 2);
    ladder.climbed(kPlanned, true);
    ladder.climbed(kPlanned, true);
    EXPECT_EQ(ladder.price(), 5 * kPlanned / 4);
    EXPECT_TRUE(ladder.dear());
}

TEST(LadderTest, Refused)
{
    Ladder ladder = prepared();
    ladder.climbed(2 * kPlanned, false);
    EXPECT_EQ(ladder.price(), 5 * kPlanned);
    ladder.climbed(2 * kPlanned, false);
    EXPECT_EQ(ladder.price(), 7 * kPlanned);
    ladder.weigh({.factor = 7 * kPlanned});
    EXPECT_FALSE(ladder.dear());
    ladder.weigh({.factor = 7 * kPlanned + 1});
    EXPECT_TRUE(ladder.dear());
    ladder.climbed(kPlanned, true);
    EXPECT_EQ(ladder.price(), 2 * kPlanned);
}

TEST(LadderTest, Solves)
{
    Ladder ladder = prepared();
    ladder.weigh({.factor = kPlanned, .side = kSide});
    ladder.serve(10, 10 * kSide);
    EXPECT_EQ(ladder.price(), 2 * kPlanned + 10 * kSide);
    EXPECT_EQ(ladder.quota().growth, kPlanned);
    ladder.climbed(kPlanned, true);
    ladder.serve(2, 2 * kSide);
    EXPECT_EQ(ladder.quota().growth, kPlanned / 2);
}

TEST(LadderTest, Corrected)
{
    Ladder ladder = prepared();
    ladder.climbed(kPlanned, true);
    ladder.serve(4, 3 * 4 * kSide);
    EXPECT_EQ(ladder.price(), kPlanned + 3 * 4 * kSide + kPlanned / 2);
    EXPECT_EQ(ladder.quota().growth, 2 * 4 * kSide + kPlanned / 2);
    ladder.weigh({.factor = kPlanned, .side = kSide});
    ladder.serve(4, 4 * kSide);
    EXPECT_EQ(ladder.quota().growth, 2 * 4 * kSide + kPlanned / 2);
}

TEST(LadderTest, Asked)
{
    Ladder ladder = prepared();
    EXPECT_EQ(ladder.quota().sides, 0);
    for (const Index sides : {2, 2, 2, 2, 12})
    {
        ladder.serve(sides, sides * kSide);
        EXPECT_EQ(ladder.quota().sides, sides);
    }
    ladder.serve(0, 0);
    EXPECT_EQ(ladder.quota().sides, 6);
    ladder.serve(0, 0);
    EXPECT_EQ(ladder.quota().sides, 4);
    ladder.serve(7, 7 * kSide);
    EXPECT_EQ(ladder.quota().sides, 3);
    ladder.serve(0, 0);
    EXPECT_EQ(ladder.quota().sides, 3);
}

TEST(LadderTest, Idle)
{
    Ladder ladder = prepared();
    ladder.serve(20, 20 * kSide);
    for (int k = 0; k < 20; ++k)
    {
        ladder.serve(0, 0);
    }
    EXPECT_EQ(ladder.quota().sides, 1);
}

TEST(LadderTest, Gain)
{
    for (const Offset side : {kSide, 3 * kSide})
    {
        Ladder ladder = prepared();
        ladder.climbed(kPlanned, true);
        ladder.serve(10, 10 * kSide);
        ladder.weigh({.factor = kPlanned, .side = side});
        EXPECT_EQ(ladder.dear(), side > kSide);
    }
}

TEST(LadderTest, Lasting)
{
    Ladder ladder = prepared();
    EXPECT_EQ(factors(ladder, 3 * kPlanned / 2), 5);
    climb(ladder, kPlanned);
    EXPECT_FALSE(ladder.dear());
}

TEST(LadderTest, Regime)
{
    const Offset strict = 4 * kPlanned;
    Ladder ladder = prepared();
    ladder.weigh({.factor = strict});
    for (int k = 0; k < 25; ++k)
    {
        climb(ladder, kPlanned);
    }
    EXPECT_EQ(climbs(ladder, 8 * kPlanned), 1);
    const int first = factors(ladder, strict);
    EXPECT_EQ(first, 2);
    climb(ladder, 8 * kPlanned);
    EXPECT_GE(factors(ladder, strict), first);
    climb(ladder, kPlanned);
    climb(ladder, kPlanned);
    EXPECT_TRUE(ladder.dear());
}

TEST(LadderTest, Tries)
{
    const Offset strict = 3 * kPlanned;
    const Offset dear = 4 * kPlanned;
    Ladder ladder = prepared();
    ladder.weigh({.factor = strict});
    climb(ladder, dear);
    const int first = factors(ladder, strict);
    climb(ladder, dear);
    const int second = factors(ladder, strict);
    EXPECT_GT(second, first);
    ladder.climbed(dear, false);
    EXPECT_GT(factors(ladder, strict), second);
    climb(ladder, kPlanned);
    climb(ladder, kPlanned);
    EXPECT_TRUE(ladder.dear());
    climb(ladder, dear);
    climb(ladder, dear);
    EXPECT_EQ(factors(ladder, strict), first);
}

TEST(LadderTest, Anew)
{
    const Offset strict = 3 * kPlanned;
    Ladder ladder = prepared();
    ladder.weigh({.factor = strict});
    climb(ladder, 6 * kPlanned);
    EXPECT_EQ(factors(ladder, strict), 4);
    ladder.climbed(kPlanned, false);
    EXPECT_GT(ladder.price(), 6 * kPlanned);
    factors(ladder, strict);
    climb(ladder, kPlanned);
    EXPECT_TRUE(ladder.dear());
}

TEST(LadderTest, Loss)
{
    const Offset strict = 3 * kPlanned;
    Ladder ladder = prepared();
    ladder.weigh({.factor = strict});
    climb(ladder, kPlanned);
    climb(ladder, 6 * kPlanned);
    EXPECT_GT(factors(ladder, strict), 0);
    climb(ladder, kPlanned);
    EXPECT_TRUE(ladder.dear());
}

TEST(LadderTest, Unlucky)
{
    Ladder ladder = prepared();
    ladder.weigh({.factor = 5 * kPlanned / 2});
    for (int k = 0; k < 5; ++k)
    {
        climb(ladder, kPlanned);
    }
    climb(ladder, 5 * kPlanned / 2);
    EXPECT_TRUE(ladder.dear());
}

TEST(LadderTest, Return)
{
    const Offset work = 6 * kPlanned / 5;
    Ladder ladder = prepared();
    ladder.weigh({.factor = 100 * kPlanned});
    const int first = climbs(ladder, work);
    EXPECT_GE(first, 6);
    EXPECT_LE(first, 9);
    ladder.weigh({.factor = 100 * kPlanned});
    EXPECT_GT(climbs(ladder, work), 3 * first / 2);
    ladder.weigh({.factor = kPlanned});
    EXPECT_FALSE(ladder.dear());
    ladder.weigh({.factor = 100 * kPlanned});
    EXPECT_LE(climbs(ladder, work), first);
}

TEST(LadderTest, Overruns)
{
    const Offset work = 6 * kPlanned / 5;
    const Load strict{.factor = kPlanned, .side = 10 * kPlanned};
    Ladder ladder = prepared();
    ladder.weigh({.factor = kPlanned, .side = kSide});
    ladder.serve(10, 10 * kSide);
    ladder.weigh(strict);
    const int first = climbs(ladder, work);
    ladder.weigh(strict);
    EXPECT_GT(climbs(ladder, work), 3 * first / 2);
}

TEST(LadderTest, Served)
{
    const Index sides = 30;
    for (const Offset passes : {1, 2})
    {
        Ladder ladder = prepared();
        ladder.weigh({.factor = 100 * kPlanned});
        for (int k = 0; k < 3; ++k)
        {
            EXPECT_TRUE(ladder.dear());
            ladder.climbed(kPlanned, true);
            ladder.serve(sides, passes * sides * kSide);
        }
        EXPECT_EQ(ladder.dear(), passes == 1);
    }
}

TEST(LadderTest, Lost)
{
    Ladder ladder = prepared();
    for (const Offset tries : {1, 2, 3})
    {
        ladder.climbed(kPlanned, false);
        const Offset price = ladder.price();
        EXPECT_EQ(factors(ladder, 2 * kPlanned), tries * price / kPlanned + 1);
    }
}

TEST(LadderTest, Prepared)
{
    Ladder ladder = prepared();
    ladder.weigh({.factor = kLargestOffset});
    ladder.climbed(kLargestOffset, false);
    ladder.climbed(kLargestOffset, false);
    EXPECT_EQ(ladder.price(), kLargestOffset);
    ladder.prepare({.factor = kPlanned, .side = kSide});
    EXPECT_FALSE(ladder.dear());
    EXPECT_EQ(ladder.price(), 2 * kPlanned);
}

}
