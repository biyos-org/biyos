#include "core/numeric/lesser.hpp"

#include "core/numbers.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>

using biyos::lesser;
using biyos::Real;

namespace
{

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

}

TEST(LesserTest, Values)
{
    EXPECT_EQ(lesser(1.0, 2.0), 1.0);
    EXPECT_EQ(lesser(2.0, 1.0), 1.0);
    EXPECT_EQ(lesser(kInfinity, -3.0), -3.0);
}

TEST(LesserTest, Nan)
{
    EXPECT_TRUE(std::isnan(lesser(kNan, 1.0)));
    EXPECT_TRUE(std::isnan(lesser(1.0, kNan)));
    EXPECT_TRUE(std::isnan(lesser(kNan, kNan)));
}
