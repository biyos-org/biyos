#include "core/numeric/exact.hpp"
#include "core/numeric/limits.hpp"

#include <gtest/gtest.h>

#include <limits>

using biyos::exact_product;
using biyos::exact_sum;
using biyos::halvable;
using biyos::kInfinity;
using biyos::kLargest;
using biyos::kTiniest;

TEST(HalfTest, Exact)
{
    EXPECT_TRUE(halvable(3.0));
    EXPECT_TRUE(halvable(0.0));
    EXPECT_TRUE(halvable(kLargest));
    EXPECT_TRUE(halvable(2.0 * kTiniest));
    EXPECT_TRUE(halvable(-6.0 * kTiniest));
    EXPECT_TRUE(halvable(2.0 * 1.7e-300));
}

TEST(HalfTest, Rounded)
{
    EXPECT_FALSE(halvable(kTiniest));
    EXPECT_FALSE(halvable(3.0 * kTiniest));
    EXPECT_FALSE(halvable(-3.0 * kTiniest));
}

TEST(SumTest, Exact)
{
    EXPECT_TRUE(exact_sum(0.0, 0.0));
    EXPECT_TRUE(exact_sum(0.1, 0.0));
    EXPECT_TRUE(exact_sum(-0.1, 0.1));
    EXPECT_TRUE(exact_sum(1.0, 0x1p-52));
    EXPECT_TRUE(exact_sum(kTiniest, kTiniest));
    EXPECT_TRUE(exact_sum(0.3, -0.1));
}

TEST(SumTest, Rounded)
{
    EXPECT_FALSE(exact_sum(1.0, 0x1p-53));
    EXPECT_FALSE(exact_sum(0x1p-53, 1.0));
    EXPECT_FALSE(exact_sum(0.1, 0.2));
    EXPECT_FALSE(exact_sum(1.0, -kTiniest));
}

TEST(SumTest, Overflow)
{
    EXPECT_FALSE(exact_sum(kLargest, kLargest));
    EXPECT_FALSE(exact_sum(kInfinity, 1.0));
    EXPECT_FALSE(exact_sum(1.0, -kInfinity));
    EXPECT_FALSE(exact_sum(std::numeric_limits<double>::quiet_NaN(), 1.0));
}

TEST(ProductTest, Exact)
{
    EXPECT_TRUE(exact_product(0.1, 1.0));
    EXPECT_TRUE(exact_product(0.1, -2.0));
    EXPECT_TRUE(exact_product(3.0, 0.75));
    EXPECT_TRUE(exact_product(0.0, 0.1));
    EXPECT_TRUE(exact_product(0.1, -0.0));
    EXPECT_TRUE(exact_product(0x1p-484, 0x1p-485));
}

TEST(ProductTest, Rounded)
{
    EXPECT_FALSE(exact_product(0.1, 0.1));
    EXPECT_FALSE(exact_product(0.1, 3.0));
    EXPECT_FALSE(exact_product(kLargest, 1.0 + 0x1p-52));
}

TEST(ProductTest, Underflow)
{
    const double odd = 1.0 + 0x1p-52;
    EXPECT_FALSE(exact_product(kTiniest, 0.5));
    EXPECT_FALSE(exact_product(kTiniest, kTiniest));
    EXPECT_FALSE(exact_product(odd, odd * 0x1p-1000));
}

TEST(ProductTest, Overflow)
{
    EXPECT_FALSE(exact_product(kLargest, 2.0));
    EXPECT_FALSE(exact_product(kInfinity, 1.0));
    EXPECT_FALSE(exact_product(0.0, kInfinity));
    EXPECT_FALSE(exact_product(std::numeric_limits<double>::quiet_NaN(), 1.0));
}
