#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "ipm/form/pair.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/pairs/penalty.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <vector>

namespace
{

using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::Real;
using biyos::ipm::Dynamic;
using biyos::ipm::Gap;
using biyos::ipm::Pair;
using biyos::ipm::Standing;

constexpr Real kStuck = 100.0;
constexpr Real kBar = 1.0 / Dynamic::kExcess;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Standing kHeld{};
constexpr Standing kRefused{.refused = true};
constexpr Standing kRestored{.restored = true};
constexpr Gap kWeak{.total = kStuck, .weak = true};
constexpr Pair kPair{.p = {.variable = 0}, .q = {.variable = 1}};

using Decisions = std::vector<bool>;
using Point = std::vector<Real>;
using Standings = std::vector<Standing>;

Decisions decisions(const std::vector<Real> &gaps, Real scale = 1.0)
{
    Dynamic rule;
    Decisions raised;
    for (const Real gap : gaps)
    {
        raised.push_back(rule.raise({.total = scale * gap, .weak = true}, kHeld));
    }
    return raised;
}

Decisions decisions(const Gap &gap, const Standings &standings)
{
    Dynamic rule;
    Decisions raised;
    for (const Standing &standing : standings)
    {
        raised.push_back(rule.raise(gap, standing));
    }
    return raised;
}

void settle(Dynamic &rule)
{
    rule.raise({.total = kStuck}, kHeld);
    rule.raise({.total = kStuck}, kHeld);
}

bool weak(const Point &slopes, Real mu = 0.0, const Point &x = {1.0, 1.0})
{
    return Dynamic().weak(kPair, {.mu = mu, .slopes = slopes}, x);
}

}

TEST(DynamicTest, Start)
{
    EXPECT_EQ(Dynamic().penalty(), 1.0);
}

TEST(DynamicTest, Window)
{
    EXPECT_EQ(decisions({kStuck, kStuck, kStuck}), (Decisions{false, false, true}));
    EXPECT_EQ(decisions({kStuck, 50.0, 80.0, 80.0}), (Decisions{false, false, false, true}));
    EXPECT_EQ(decisions({50.0, kStuck, 80.0, 80.0, 80.0}),
              (Decisions{false, false, false, false, true}));
}

TEST(DynamicTest, Decreasing)
{
    EXPECT_EQ(decisions({1000.0, 800.0, 600.0, 400.0, 200.0}), Decisions(5, false));
}

TEST(DynamicTest, Stalled)
{
    Dynamic exact;
    settle(exact);
    EXPECT_FALSE(exact.raise({.total = 0.9 * kStuck, .weak = true}, kHeld));
    Dynamic above;
    settle(above);
    EXPECT_TRUE(above.raise({.total = 0.91 * kStuck, .weak = true}, kHeld));
}

TEST(DynamicTest, Weak)
{
    EXPECT_TRUE(weak({0.0, 0.0}));
    EXPECT_TRUE(weak({-50.0, -50.0}));
    EXPECT_TRUE(weak({0.9 * kBar, 0.9 * kBar}));
    EXPECT_FALSE(weak({kBar, 0.0}));
    EXPECT_FALSE(weak({0.0, kBar}));
    EXPECT_FALSE(weak({50.0, -50.0}));
    EXPECT_FALSE(weak({-50.0, 50.0}));
}

TEST(DynamicTest, Barrier)
{
    EXPECT_TRUE(weak({-50.0, -50.0}, 0.9 * kBar));
    EXPECT_FALSE(weak({-50.0, -50.0}, kBar));
}

TEST(DynamicTest, Values)
{
    EXPECT_TRUE(weak({0.3, 0.1}, 0.0, {2.0, 4.0}));
    EXPECT_FALSE(weak({0.5, 0.1}, 0.0, {2.0, 4.0}));
    EXPECT_FALSE(weak({0.3, 0.3}, 0.0, {2.0, 4.0}));
    EXPECT_FALSE(weak({-1.0, -1.0}, 0.0, {0.0, 0.0}));
    EXPECT_FALSE(weak({-1.0, -1.0}, 0.0, {0.0, 1.0}));
}

TEST(DynamicTest, Signed)
{
    const Pair pair{.p = {.variable = 1, .sign = -1.0, .bound = 5.0},
                    .q = {.variable = 0, .sign = 1.0, .bound = 2.0}};
    const Point x{3.0, 4.0};
    const Point pulling{-1.0, 1.0};
    const Point held{-1.0, -1.0};
    EXPECT_TRUE(Dynamic().weak(pair, {.slopes = pulling}, x));
    EXPECT_FALSE(Dynamic().weak(pair, {.slopes = held}, x));
}

TEST(DynamicTest, Nonfinite)
{
    EXPECT_FALSE(weak({kNan, -1.0}));
    EXPECT_FALSE(weak({-1.0, kNan}));
    EXPECT_FALSE(weak({kInfinity, -1.0}));
    EXPECT_FALSE(weak({-1.0, kInfinity}));
}

TEST(DynamicTest, Needed)
{
    Dynamic rule;
    const Point slopes{5.0 * kBar, 5.0 * kBar};
    const Point x{1.0, 1.0};
    EXPECT_FALSE(rule.weak(kPair, {.slopes = slopes}, x));
    settle(rule);
    EXPECT_FALSE(rule.raise({.total = kStuck}, kHeld));
    EXPECT_TRUE(rule.raise(kWeak, kHeld));
    EXPECT_TRUE(rule.weak(kPair, {.slopes = slopes}, x));
}

TEST(DynamicTest, Refused)
{
    const Gap apart{.total = 1.0, .open = true};
    const Gap closed{.total = 1.0};
    EXPECT_EQ(decisions(closed, Standings(4, kRefused)), Decisions(4, false));
    EXPECT_EQ(decisions(apart, Standings(4, kHeld)), Decisions(4, false));
    EXPECT_EQ(decisions(apart, {kRefused, kRefused, kHeld}), (Decisions{false, false, false}));
    EXPECT_EQ(decisions(apart, {kHeld, kHeld, kRefused}), (Decisions{false, false, true}));
}

TEST(DynamicTest, Raised)
{
    Dynamic rule;
    settle(rule);
    EXPECT_TRUE(rule.raise(kWeak, kHeld));
    EXPECT_EQ(rule.penalty(), 10.0);
    settle(rule);
    EXPECT_FALSE(rule.raise({.total = kStuck}, kHeld));
    EXPECT_EQ(rule.penalty(), 10.0);
}

TEST(DynamicTest, Cleared)
{
    EXPECT_EQ(decisions({1.0, 1.0, kStuck, 1000.0, 1000.0, 1000.0}),
              (Decisions{false, false, true, false, false, true}));
}

TEST(DynamicTest, Restored)
{
    EXPECT_EQ(decisions(kWeak, {kHeld, kHeld, kRestored, kHeld, kHeld}),
              (Decisions{false, false, false, false, true}));
    EXPECT_EQ(decisions(kWeak, {kHeld, kRestored, kHeld, kHeld}),
              (Decisions{false, false, false, true}));
}

TEST(DynamicTest, Capped)
{
    Dynamic rule;
    int raises = 0;
    for (int k = 0; k < 40; ++k)
    {
        raises += rule.raise(kWeak, kHeld) ? 1 : 0;
    }
    EXPECT_EQ(raises, 8);
    EXPECT_EQ(rule.penalty(), 1.0 / std::sqrt(kEpsilon));
    EXPECT_EQ(rule.penalty(), Dynamic::kCap);
}

TEST(DynamicTest, Rescaled)
{
    const std::vector<Real> gaps{100.0, 40.0, 38.0, 37.0, 5.0, 4.9, 4.8, 0.1, 0.1, 0.1};
    for (const Real scale : {0x1p-40, 0x1p-3, 0x1p5, 0x1p40})
    {
        EXPECT_EQ(decisions(gaps, scale), decisions(gaps));
    }
}
