#include "core/numeric/finite.hpp"

#include "core/numbers.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <vector>

using biyos::all_finite;
using biyos::bounded;
using biyos::first_nonfinite;
using biyos::limited;
using biyos::product_fits;
using biyos::Real;

namespace
{

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

}

TEST(FiniteTest, Empty)
{
    EXPECT_EQ(first_nonfinite({}), 0U);
    EXPECT_TRUE(all_finite({}));
}

TEST(FiniteTest, Finite)
{
    const std::vector<Real> values{1.0, -0.0, (std::numeric_limits<Real>::max)(), 0x1p-1074};
    EXPECT_EQ(first_nonfinite(values), 4U);
    EXPECT_TRUE(all_finite(values));
}

TEST(FiniteTest, First)
{
    for (const Real bad : {kInfinity, -kInfinity, kNan})
    {
        const std::vector<Real> values{1.0, bad, 2.0, bad};
        EXPECT_EQ(first_nonfinite(values), 1U);
        EXPECT_FALSE(all_finite(values));
    }
}

TEST(FiniteTest, Front)
{
    const std::vector<Real> values{kNan, 1.0, kInfinity};
    EXPECT_EQ(first_nonfinite(values), 0U);
}

TEST(FiniteTest, Last)
{
    const std::vector<Real> values{1.0, 2.0, kNan};
    EXPECT_EQ(first_nonfinite(values), 2U);
    EXPECT_FALSE(all_finite(values));
}

TEST(FiniteTest, Bounded)
{
    EXPECT_TRUE(bounded(0.0));
    EXPECT_TRUE(bounded(-(std::numeric_limits<Real>::max)()));
    EXPECT_TRUE(bounded(kNan));
    EXPECT_FALSE(bounded(kInfinity));
    EXPECT_FALSE(bounded(-kInfinity));
}

TEST(FiniteTest, Limited)
{
    constexpr Real kLargest = (std::numeric_limits<Real>::max)();
    EXPECT_FALSE(limited(-kInfinity, kInfinity));
    EXPECT_TRUE(limited(0.0, kInfinity));
    EXPECT_TRUE(limited(-kInfinity, 0.0));
    EXPECT_TRUE(limited(-kLargest, kInfinity));
    EXPECT_TRUE(limited(-kInfinity, kLargest));
    EXPECT_TRUE(limited(kInfinity, kInfinity));
    EXPECT_TRUE(limited(-kInfinity, -kInfinity));
    EXPECT_TRUE(limited(kInfinity, -kInfinity));
    EXPECT_TRUE(limited(kNan, kInfinity));
    EXPECT_TRUE(limited(-kInfinity, kNan));
}

TEST(FiniteTest, ProductFits)
{
    EXPECT_TRUE(product_fits(2.0, -3.0));
    EXPECT_TRUE(product_fits(0.0, 1e300));
    EXPECT_TRUE(product_fits(1e-300, -0.0));
    EXPECT_FALSE(product_fits(1e200, 1e200));
    EXPECT_FALSE(product_fits(1e-200, 1e-200));
    EXPECT_FALSE(product_fits(1e-160, 1e-160));
}

TEST(FiniteTest, ExactFits)
{
    for (const Real factor : {1.0, -1.0})
    {
        EXPECT_TRUE(product_fits(factor, 1e-310));
        EXPECT_TRUE(product_fits(-1e-310, factor));
        EXPECT_FALSE(product_fits(factor, kInfinity));
    }
    EXPECT_FALSE(product_fits(0.5, 1e-310));
    EXPECT_FALSE(product_fits(1e-310, 3.0));
    EXPECT_FALSE(product_fits(0.0, kInfinity));
}
