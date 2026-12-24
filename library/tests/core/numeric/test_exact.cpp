#include "core/numeric/exact.hpp"
#include "core/numeric/limits.hpp"

#include <gtest/gtest.h>

using biyos::halvable;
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
