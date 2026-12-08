#include "linalg/vector/norm.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <vector>

namespace
{

using biyos::kInfinity;
using biyos::Real;
using biyos::linalg::infinity_norm;
using biyos::linalg::one_norm;

const Real kNan = std::nan("");

}

TEST(NormTest, Empty)
{
    EXPECT_EQ(infinity_norm({}), 0.0);
}

TEST(NormTest, Largest)
{
    EXPECT_EQ(infinity_norm(std::vector<Real>{1.0, -3.0, 2.0}), 3.0);
    EXPECT_EQ(infinity_norm(std::vector<Real>{-0.0}), 0.0);
}

TEST(NormTest, Infinite)
{
    EXPECT_EQ(infinity_norm(std::vector<Real>{1.0, -kInfinity, 2.0}), kInfinity);
}

TEST(NormTest, Nan)
{
    EXPECT_TRUE(std::isnan(infinity_norm(std::vector<Real>{kNan, 5.0})));
    EXPECT_TRUE(std::isnan(infinity_norm(std::vector<Real>{5.0, kNan})));
    EXPECT_TRUE(std::isnan(infinity_norm(std::vector<Real>{kInfinity, -kNan})));
}

TEST(NormTest, Sum)
{
    EXPECT_EQ(one_norm({}), 0.0);
    EXPECT_EQ(one_norm(std::vector<Real>{1.0, -3.0, 2.0}), 6.0);
    EXPECT_EQ(one_norm(std::vector<Real>{-0.0}), 0.0);
}

TEST(NormTest, SumNonfinite)
{
    EXPECT_EQ(one_norm(std::vector<Real>{1.0, -kInfinity}), kInfinity);
    EXPECT_TRUE(std::isnan(one_norm(std::vector<Real>{kNan, 5.0})));
    EXPECT_EQ(one_norm(std::vector<Real>{kInfinity, -kInfinity}), kInfinity);
}
