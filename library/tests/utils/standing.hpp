#pragma once

#include "ipm/form/problem.hpp"

#include <gtest/gtest.h>

namespace biyos::test
{

inline constexpr ipm::Standing kStanding{
    .mu = 0.125,
    .product = 0.5,
    .refused = true,
    .restored = true,
};

inline void expect_same(const ipm::Standing &actual, const ipm::Standing &expected)
{
    EXPECT_EQ(actual.mu, expected.mu);
    EXPECT_EQ(actual.product, expected.product);
    EXPECT_EQ(actual.refused, expected.refused);
    EXPECT_EQ(actual.restored, expected.restored);
}

}
