#pragma once

#include "core/numbers.hpp"
#include "ipm/form/problem.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>

namespace biyos::test
{

inline constexpr std::array<Real, 3> kSlopes{0.25, -2.0, 4.0};
inline constexpr ipm::Standing kStanding{
    .mu = 0.125,
    .product = 0.5,
    .slopes = kSlopes,
    .refused = true,
    .restored = true,
};

inline void expect_same(const ipm::Standing &actual, const ipm::Standing &expected)
{
    EXPECT_EQ(actual.mu, expected.mu);
    EXPECT_EQ(actual.product, expected.product);
    EXPECT_TRUE(std::ranges::equal(actual.slopes, expected.slopes));
    EXPECT_EQ(actual.refused, expected.refused);
    EXPECT_EQ(actual.restored, expected.restored);
}

}
