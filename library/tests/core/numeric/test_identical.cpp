#include "core/numeric/identical.hpp"

#include "core/numbers.hpp"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>

using biyos::Bits;
using biyos::identical;
using biyos::precedes;
using biyos::Real;

TEST(IdenticalTest, Equal)
{
    EXPECT_TRUE(identical(1.5, 1.5));
    EXPECT_FALSE(identical(1.0, std::nextafter(1.0, 2.0)));
}

TEST(IdenticalTest, Zeros)
{
    EXPECT_TRUE(identical(0.0, 0.0));
    EXPECT_FALSE(identical(0.0, -0.0));
}

TEST(IdenticalTest, NaNs)
{
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    const Real other = std::bit_cast<Real>(std::bit_cast<Bits>(nan) | 1);
    EXPECT_TRUE(identical(nan, nan));
    EXPECT_FALSE(identical(nan, other));
}

TEST(IdenticalTest, Order)
{
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    const Real infinity = std::numeric_limits<Real>::infinity();
    const Real tiny = std::numeric_limits<Real>::denorm_min();
    const std::array ordered{-nan, -infinity, -1.0, -tiny, -0.0, 0.0, tiny, 1.0, infinity, nan};
    for (std::size_t i = 0; i < ordered.size(); ++i)
    {
        EXPECT_FALSE(precedes(ordered[i], ordered[i]));
        for (std::size_t j = i + 1; j < ordered.size(); ++j)
        {
            EXPECT_TRUE(precedes(ordered[i], ordered[j]));
            EXPECT_FALSE(precedes(ordered[j], ordered[i]));
        }
    }
}
