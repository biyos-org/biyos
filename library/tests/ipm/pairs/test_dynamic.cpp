#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/pairs/penalty.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <vector>

namespace
{

using biyos::kEpsilon;
using biyos::Real;
using biyos::ipm::Dynamic;
using biyos::ipm::Gap;
using biyos::ipm::Standing;

constexpr Real kLimit = Dynamic::kExcess;
constexpr Real kStuck = 100.0;
constexpr Standing kUnit{.mu = 1.0, .product = 1.0};
constexpr Standing kRefused{.mu = 1.0, .product = 1.0, .refused = true};
constexpr Standing kRestored{.mu = 1.0, .product = 1.0, .restored = true};

using Decisions = std::vector<bool>;
using Standings = std::vector<Standing>;

Decisions decisions(const std::vector<Real> &gaps, Real scale = 1.0)
{
    const Standing standing{.mu = scale, .product = scale};
    Dynamic rule;
    Decisions raised;
    for (const Real gap : gaps)
    {
        raised.push_back(rule.raise({.total = scale * gap, .largest = scale * gap}, standing));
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

void settle(Dynamic &rule, Real total)
{
    rule.raise({.total = total, .largest = 0.0}, kUnit);
    rule.raise({.total = total, .largest = 0.0}, kUnit);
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
    settle(exact, kStuck);
    EXPECT_FALSE(exact.raise({.total = 0.9 * kStuck, .largest = kStuck}, kUnit));
    Dynamic above;
    settle(above, kStuck);
    EXPECT_TRUE(above.raise({.total = 0.91 * kStuck, .largest = kStuck}, kUnit));
}

TEST(DynamicTest, Excessive)
{
    Dynamic rule;
    settle(rule, kLimit);
    EXPECT_FALSE(rule.raise({.total = kLimit, .largest = kLimit}, kUnit));
    EXPECT_TRUE(rule.raise({.total = kLimit, .largest = kLimit + 0.5}, kUnit));
    settle(rule, kLimit);
    EXPECT_FALSE(rule.raise({.total = kLimit, .largest = 0.1 * kLimit}, kUnit));
    EXPECT_TRUE(rule.raise({.total = kLimit, .largest = 0.2 * kLimit}, kUnit));
}

TEST(DynamicTest, Product)
{
    constexpr Standing kUncentred{.mu = 1e-6, .product = kStuck};
    const Gap apart{.total = kStuck, .largest = kStuck, .open = true};
    EXPECT_EQ(decisions(apart, Standings(4, kUncentred)), Decisions(4, false));
}

TEST(DynamicTest, Refused)
{
    const Gap apart{.total = 1.0, .largest = 1.0, .open = true};
    const Gap closed{.total = 1.0, .largest = 1.0, .open = false};
    EXPECT_EQ(decisions(closed, Standings(4, kRefused)), Decisions(4, false));
    EXPECT_EQ(decisions(apart, Standings(4, kUnit)), Decisions(4, false));
    EXPECT_EQ(decisions(apart, {kRefused, kRefused, kUnit}), (Decisions{false, false, false}));
    EXPECT_EQ(decisions(apart, {kUnit, kUnit, kRefused}), (Decisions{false, false, true}));
}

TEST(DynamicTest, Raised)
{
    Dynamic rule;
    settle(rule, kStuck);
    EXPECT_TRUE(rule.raise({.total = kStuck, .largest = kStuck}, kUnit));
    EXPECT_EQ(rule.penalty(), 10.0);
    settle(rule, kStuck);
    EXPECT_FALSE(rule.raise({.total = kStuck, .largest = 0.0}, kUnit));
    EXPECT_EQ(rule.penalty(), 10.0);
}

TEST(DynamicTest, Cleared)
{
    EXPECT_EQ(decisions({1.0, 1.0, kStuck, 1000.0, 1000.0, 1000.0}),
              (Decisions{false, false, true, false, false, true}));
}

TEST(DynamicTest, Restored)
{
    const Gap stuck{.total = kStuck, .largest = kStuck, .open = true};
    EXPECT_EQ(decisions(stuck, {kUnit, kUnit, kRestored, kUnit, kUnit}),
              (Decisions{false, false, false, false, true}));
    EXPECT_EQ(decisions(stuck, {kUnit, kRestored, kUnit, kUnit}),
              (Decisions{false, false, false, true}));
}

TEST(DynamicTest, Capped)
{
    Dynamic rule;
    int raises = 0;
    for (int k = 0; k < 40; ++k)
    {
        raises += rule.raise({.total = kStuck, .largest = kStuck}, kUnit) ? 1 : 0;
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
