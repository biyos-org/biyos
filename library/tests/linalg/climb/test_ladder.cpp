#include "linalg/climb/ladder.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <optional>

namespace
{

using biyos::kLargestOffset;
using biyos::Offset;
using biyos::Real;
using biyos::linalg::Ladder;

constexpr Real kFirst = 0x1p-26;
constexpr Real kSecond = 0x1p-16;
constexpr Real kCeiling = 0x1p-6;
constexpr Real kReach = Ladder::kLimit * (kSecond / kFirst);
constexpr Offset kPlanned = 1000;
constexpr Offset kSolves = 100;

Ladder prepared()
{
    Ladder ladder;
    ladder.prepare(kPlanned);
    return ladder;
}

Ladder overrun()
{
    Ladder ladder = prepared();
    ladder.weigh(ladder.price() + 1);
    return ladder;
}

int climbs(Ladder &ladder, Offset work)
{
    int count = 0;
    while (ladder.dear())
    {
        ladder.climbed(work, true);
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
    EXPECT_EQ(ladder.next(kFirst, 0.99 * kReach, kCeiling), kSecond);
    EXPECT_EQ(ladder.next(kFirst, 1.01 * kReach, kCeiling), std::nullopt);
    EXPECT_EQ(ladder.next(kFirst, std::nullopt, kCeiling), kSecond);
    EXPECT_EQ(ladder.next(kSecond, Ladder::kLimit, kCeiling), std::nullopt);
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    EXPECT_EQ(ladder.next(kFirst, nan, kCeiling), std::nullopt);
}

TEST(LadderTest, Fall)
{
    Ladder ladder = prepared();
    ladder.next(kFirst, 1.0, kCeiling);
    ladder.next(kSecond, 0.5, kCeiling);
    EXPECT_EQ(ladder.next(kFirst, 1.0, kCeiling), std::nullopt);
    EXPECT_EQ(ladder.next(kFirst, 1.9 * Ladder::kLimit, kCeiling), kSecond);
    ladder.climbed(kPlanned, true);
    EXPECT_EQ(ladder.next(kFirst, 1.0, kCeiling), kSecond);
}

TEST(LadderTest, Blind)
{
    Ladder ladder = prepared();
    ladder.next(kFirst, std::nullopt, kCeiling);
    ladder.next(kSecond, 1.0, kCeiling);
    EXPECT_EQ(ladder.next(kFirst, 0.99 * kReach, kCeiling), kSecond);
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
    ladder.weigh(ladder.price());
    EXPECT_FALSE(ladder.dear());
    ladder.weigh(ladder.price() + 1);
    EXPECT_TRUE(ladder.dear());
    ladder.weigh(kPlanned);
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
    ladder.weigh(7 * kPlanned);
    EXPECT_FALSE(ladder.dear());
    ladder.weigh(7 * kPlanned + 1);
    EXPECT_TRUE(ladder.dear());
    ladder.climbed(kPlanned, true);
    EXPECT_EQ(ladder.price(), 2 * kPlanned);
}

TEST(LadderTest, Solves)
{
    Ladder ladder = prepared();
    ladder.weigh(kPlanned);
    ladder.serve(kSolves, kSolves);
    EXPECT_EQ(ladder.price(), 2 * kPlanned);
    ladder.climbed(kPlanned, true);
    ladder.serve(5 * kSolves, kSolves);
    const Offset climb = kPlanned + 5 * kSolves;
    EXPECT_EQ(ladder.price(), climb + kPlanned / 2 - kSolves);
}

TEST(LadderTest, Lasting)
{
    Ladder ladder = prepared();
    const Offset strict = 3 * kPlanned / 2;
    for (int k = 0; k < 2; ++k)
    {
        ladder.weigh(strict);
        EXPECT_FALSE(ladder.dear());
        ladder.serve(0, 0);
    }
    EXPECT_FALSE(ladder.dear());
    ladder.weigh(strict);
    ladder.serve(0, 0);
    EXPECT_TRUE(ladder.dear());
    ladder.climbed(kPlanned, true);
    EXPECT_FALSE(ladder.dear());
}

TEST(LadderTest, Return)
{
    const Offset work = 6 * kPlanned / 5;
    Ladder ladder = prepared();
    ladder.weigh(100 * kPlanned);
    const int first = climbs(ladder, work);
    EXPECT_GE(first, 6);
    EXPECT_LE(first, 9);
    ladder.weigh(100 * kPlanned);
    EXPECT_GT(climbs(ladder, work), first);
    ladder.weigh(kPlanned);
    EXPECT_FALSE(ladder.dear());
    ladder.weigh(100 * kPlanned);
    EXPECT_LE(climbs(ladder, work), first);
}

TEST(LadderTest, Served)
{
    const Offset solves = 3 * kPlanned;
    for (const Offset least : {solves, Offset{0}})
    {
        Ladder ladder = prepared();
        ladder.weigh(100 * kPlanned);
        for (int k = 0; k < 2; ++k)
        {
            EXPECT_TRUE(ladder.dear());
            ladder.climbed(kPlanned, true);
            ladder.serve(solves, least);
        }
        EXPECT_EQ(ladder.dear(), least == solves);
    }
}

TEST(LadderTest, Prepared)
{
    Ladder ladder = prepared();
    ladder.weigh(kLargestOffset);
    ladder.climbed(kLargestOffset, false);
    ladder.climbed(kLargestOffset, false);
    EXPECT_EQ(ladder.price(), kLargestOffset);
    ladder.prepare(kPlanned);
    EXPECT_FALSE(ladder.dear());
    EXPECT_EQ(ladder.price(), 2 * kPlanned);
}

}
