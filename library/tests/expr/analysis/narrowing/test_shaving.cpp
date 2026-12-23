#include "bounds.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "expr/analysis/narrowing/parts.hpp"
#include "expr/analysis/narrowing/shaving.hpp"

#include <gtest/gtest.h>

using biyos::Interval;
using biyos::kInfinity;
using biyos::shifted;
using biyos::narrowing::apart;
using biyos::narrowing::shaved;
using biyos::test::exact;

TEST(NarrowingTest, ShavedEnds)
{
    const auto misses = [](Interval part) { return apart(part, {1.0, 2.0}); };
    const Interval found = shaved({-9.0, 9.0}, misses);
    EXPECT_TRUE(exact(found, shifted(1.0, -1), shifted(2.0, 1)));
    EXPECT_TRUE(exact(shaved({1.0, 1.5}, misses), 1.0, 1.5));
    EXPECT_TRUE(shaved({3.0, 9.0}, misses).is_empty());
}

TEST(NarrowingTest, OpenEnds)
{
    int evaluations = 0;
    const auto misses = [&evaluations](Interval part)
    {
        ++evaluations;
        return part.is_empty();
    };
    EXPECT_TRUE(exact(shaved(Interval::entire(), misses), -kInfinity, kInfinity));
    EXPECT_EQ(evaluations, 3);
}
