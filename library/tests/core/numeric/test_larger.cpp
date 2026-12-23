#include "core/numeric/larger.hpp"

#include "core/numbers.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>

using biyos::larger;
using biyos::Real;

namespace
{

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

}

TEST(LargerTest, Values)
{
    EXPECT_EQ(larger(1.0, 2.0), 2.0);
    EXPECT_EQ(larger(2.0, 1.0), 2.0);
    EXPECT_EQ(larger(-kInfinity, -3.0), -3.0);
}

TEST(LargerTest, Nan)
{
    EXPECT_TRUE(std::isnan(larger(kNan, 1.0)));
    EXPECT_TRUE(std::isnan(larger(1.0, kNan)));
    EXPECT_TRUE(std::isnan(larger(kNan, kNan)));
}
