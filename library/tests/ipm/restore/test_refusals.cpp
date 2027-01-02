#include "core/numbers.hpp"
#include "ipm/utils/refusals.hpp"

#include <gtest/gtest.h>

#include <utility>

namespace
{

using biyos::Real;
using biyos::ipm::Refusal;
using biyos::ipm::Refusals;

constexpr Real kMu = 0.5;
constexpr Real kSmall = 1e-9;
constexpr Refusal kAt{.measures = {.objective = 8.0}, .shift = 9.0};

Refusal refused(Real objective, Real shift = kAt.shift) noexcept
{
    return {.measures = {.objective = objective}, .shift = shift};
}

}

TEST(RefusalTest, First)
{
    Refusals refusals;
    EXPECT_TRUE(refusals.yield(kAt, kMu));
    EXPECT_FALSE(refusals.yield(kAt, kMu));
}

TEST(RefusalTest, Fallen)
{
    for (const Real move : {-kSmall, kSmall})
    {
        Refusals refusals;
        refusals.yield(kAt, kMu);
        EXPECT_EQ(refusals.yield(refused(8.0 + move), kMu), move < 0.0) << move;
    }
}

TEST(RefusalTest, Barrier)
{
    for (const Real barrier : {-1.0, -3.0})
    {
        Refusals refusals;
        refusals.yield(kAt, kMu);
        Refusal refusal = refused(9.0);
        refusal.measures.barrier = barrier;
        EXPECT_EQ(refusals.yield(refusal, kMu), barrier < -2.0) << barrier;
    }
}

TEST(RefusalTest, Noise)
{
    for (const auto &[before, after] : {std::pair{0.0, 0.0}, {0.5, 0.0}, {0.0, 0.5}})
    {
        Refusals refusals;
        Refusal refusal = kAt;
        refusal.measures.noise.phi = before;
        refusals.yield(refusal, kMu);
        refusal = refused(7.75);
        refusal.measures.noise.phi = after;
        EXPECT_EQ(refusals.yield(refusal, kMu), before + after < 0.25) << before << ' ' << after;
    }
}

TEST(RefusalTest, Eased)
{
    Refusals refusals;
    refusals.yield(kAt, kMu);
    EXPECT_TRUE(refusals.yield(refused(8.0, 3.0), kMu));
    EXPECT_FALSE(refusals.yield(refused(8.0, 3.0), kMu));
}

TEST(RefusalTest, Credited)
{
    for (const Real noise : {0.3, 0.6})
    {
        Refusals refusals;
        refusals.yield(kAt, kMu);
        Refusal refusal = refused(7.75, 3.0);
        refusal.measures.noise.phi = noise;
        EXPECT_TRUE(refusals.yield(refusal, kMu));
        refusal.measures.objective = 7.5;
        EXPECT_EQ(refusals.yield(refusal, kMu), noise < 0.5) << noise;
    }
}

TEST(RefusalTest, Risen)
{
    Refusals refusals;
    refusals.yield(kAt, kMu);
    EXPECT_TRUE(refusals.yield(refused(12.0, 3.0), kMu));
    EXPECT_FALSE(refusals.yield(refused(10.0, 3.0), kMu));
}

TEST(RefusalTest, Cleared)
{
    Refusals refusals;
    refusals.yield(kAt, kMu);
    refusals.clear();
    EXPECT_TRUE(refusals.yield(refused(8.0, 3.0), kMu));
    EXPECT_FALSE(refusals.yield(refused(8.0, 3.0), kMu));
}
