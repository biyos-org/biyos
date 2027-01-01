#include "core/numeric/exact.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/zero.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <vector>

using biyos::exact_product;
using biyos::exact_sum;
using biyos::ExactSum;
using biyos::half_unit;
using biyos::halvable;
using biyos::is_zero;
using biyos::kInfinity;
using biyos::kLargest;
using biyos::kTiniest;

namespace
{

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

ExactSum total_of(const std::vector<double> &values)
{
    ExactSum sum;
    for (const double value : values)
    {
        sum.add(value);
    }
    return sum;
}

}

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
    EXPECT_FALSE(exact_sum(kNaN, 1.0));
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
    EXPECT_FALSE(exact_product(kNaN, 1.0));
}

TEST(HalfUnitTest, Spacing)
{
    EXPECT_DOUBLE_EQ(half_unit(1.0), 0x1p-53);
    EXPECT_DOUBLE_EQ(half_unit(-3.0), 0x1p-52);
    EXPECT_DOUBLE_EQ(half_unit(std::nextafter(1.0, 0.0)), 0x1p-54);
    EXPECT_DOUBLE_EQ(half_unit(kLargest), 0x1p970);
}

TEST(HalfUnitTest, Nothing)
{
    EXPECT_TRUE(is_zero(half_unit(0.0)));
    EXPECT_TRUE(is_zero(half_unit(-0.0)));
    EXPECT_TRUE(is_zero(half_unit(kTiniest)));
}

TEST(ExactSumTest, Value)
{
    EXPECT_EQ(ExactSum().value(), 0.0);
    EXPECT_EQ(total_of({1e16, 1.0, -1e16}).value(), 1.0);
    EXPECT_EQ(total_of({0x1p60, 0x1p-60, -0x1p60}).value(), 0x1p-60);
    EXPECT_EQ(total_of({0.1, 0.2}).value(), 0.1 + 0.2);
    ExactSum square;
    square.add_product(1.0, 1e8 + 1.0, 1e8 + 1.0);
    square.add(-1e16);
    EXPECT_EQ(square.value(), 2e8 + 1.0);
}

TEST(ExactSumTest, Underflow)
{
    ExactSum sum;
    sum.add_product(1e17, 1.0);
    sum.add_product(1e-300, 1.0);
    sum.add_product(1.0, 1e-200, 1e-200);
    sum.add_product(3.0, 1.0);
    sum.add_product(-1e17, 1.0);
    EXPECT_FALSE(sum.known());
    EXPECT_EQ(sum.value(), 3.0);
}

TEST(ExactSumTest, Cleared)
{
    ExactSum sum;
    sum.add_product(1e-200, 1e-200);
    sum.add(1.0);
    sum.clear();
    EXPECT_TRUE(sum.known());
    EXPECT_EQ(sum.value(), 0.0);
}

TEST(ExactSumTest, Empty)
{
    const ExactSum sum;
    EXPECT_TRUE(sum.known());
    EXPECT_EQ(sum.sign(), 0);
}

TEST(ExactSumTest, Values)
{
    EXPECT_EQ(total_of({0.1, 0.2, -0.3}).sign(), 1);
    EXPECT_EQ(total_of({1e300, 1.0, -1e300}).sign(), 1);
    EXPECT_EQ(total_of({1e300, -kTiniest, -1e300}).sign(), -1);
    EXPECT_EQ(total_of({1e16, 1.0, -1e16, -1.0}).sign(), 0);
    EXPECT_EQ(total_of({0.0, -0.0}).sign(), 0);
}

TEST(ExactSumTest, Products)
{
    ExactSum decimal;
    decimal.add_product(0.1, 3.0);
    decimal.add(-0.3);
    EXPECT_EQ(decimal.sign(), 1);
    ExactSum computed;
    computed.add_product(0.1, 3.0);
    computed.add(-0.1 * 3.0);
    EXPECT_EQ(computed.sign(), -1);
}

TEST(ExactSumTest, Triples)
{
    ExactSum sum;
    sum.add_product(0.1, 0.7, 0.3);
    sum.add_product(-0.3, 0.1, 0.7);
    EXPECT_EQ(sum.sign(), 0);
    sum.add(-0x1p-200);
    EXPECT_EQ(sum.sign(), -1);
    EXPECT_TRUE(sum.known());
}

TEST(ExactSumTest, Unknown)
{
    EXPECT_FALSE(total_of({kLargest, kLargest}).known());
    EXPECT_FALSE(total_of({kLargest, kLargest, -kLargest}).known());
    EXPECT_FALSE(total_of({kInfinity, -kInfinity}).known());
    EXPECT_FALSE(total_of({kNaN, 1.0}).known());
    ExactSum lost;
    lost.add_product(1e-200, 1e-200);
    EXPECT_FALSE(lost.known());
    ExactSum nothing;
    nothing.add_product(1e-200, 0.0);
    EXPECT_TRUE(nothing.known());
}
