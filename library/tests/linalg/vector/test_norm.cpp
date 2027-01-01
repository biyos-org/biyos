#include "linalg/vector/norm.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <vector>

namespace
{

using biyos::kInfinity;
using biyos::Real;
using biyos::linalg::excess_norm;
using biyos::linalg::infinity_norm;
using biyos::linalg::one_norm;
using biyos::linalg::two_norm;

using Reals = std::vector<Real>;

const Real kNan = std::nan("");
const Real kHuge = 1e300;
constexpr std::size_t kLongest = 13;

std::vector<Real> values_with(std::size_t size, std::size_t at, Real value)
{
    std::vector<Real> values(size, -1.0);
    values[at] = value;
    return values;
}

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

TEST(NormTest, Position)
{
    for (std::size_t size = 1; size <= kLongest; ++size)
    {
        for (std::size_t at = 0; at < size; ++at)
        {
            SCOPED_TRACE(testing::Message() << "value " << at << " of " << size);
            EXPECT_EQ(infinity_norm(values_with(size, at, -3.0)), 3.0);
            EXPECT_EQ(infinity_norm(values_with(size, at, -kInfinity)), kInfinity);
            EXPECT_TRUE(std::isnan(infinity_norm(values_with(size, at, kNan))));
        }
    }
}

TEST(NormTest, Excess)
{
    EXPECT_EQ(excess_norm({}, {}), 0.0);
    EXPECT_EQ(excess_norm(Reals{1.0, -3.0, 2.0}, Reals{0.0, 2.5, 0.5}), 1.5);
    EXPECT_EQ(excess_norm(Reals{1.0, -3.0}, Reals{1.0, 4.0}), 0.0);
    EXPECT_EQ(excess_norm(Reals{1.0, -kInfinity}, Reals{0.0, 1.0}), kInfinity);
    EXPECT_TRUE(std::isnan(excess_norm(Reals{kNan, 5.0}, Reals{0.0, 0.0})));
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

TEST(NormTest, Euclidean)
{
    EXPECT_EQ(two_norm({}), 0.0);
    EXPECT_EQ(two_norm(std::vector<Real>{3.0, -4.0}), 5.0);
    EXPECT_EQ(two_norm(std::vector<Real>{-0.0}), 0.0);
}

TEST(NormTest, EuclideanScale)
{
    EXPECT_EQ(two_norm(std::vector<Real>{3.0 * kHuge, -4.0 * kHuge}), 5.0 * kHuge);
}

TEST(NormTest, EuclideanNonfinite)
{
    EXPECT_EQ(two_norm(std::vector<Real>{1.0, -kInfinity}), kInfinity);
    EXPECT_TRUE(std::isnan(two_norm(std::vector<Real>{kNan, 5.0})));
    EXPECT_TRUE(std::isnan(two_norm(std::vector<Real>{5.0, kNan})));
    EXPECT_TRUE(std::isnan(two_norm(std::vector<Real>{kInfinity, kNan})));
    EXPECT_TRUE(std::isnan(two_norm(std::vector<Real>{kNan, kInfinity})));
}
