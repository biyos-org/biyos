#include "core/basis/status.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"

#include <gtest/gtest.h>

namespace
{

using biyos::kInfinity;
using biyos::basis::nearest;
using biyos::basis::Status;

}

TEST(NearestTest, Boxed)
{
    EXPECT_EQ(nearest(1.0, 2.0, 0.0), Status::Lower);
    EXPECT_EQ(nearest(-2.0, -1.0, 0.0), Status::Upper);
    EXPECT_EQ(nearest(1.0, 2.0, 1.75), Status::Upper);
}

TEST(NearestTest, Tie)
{
    EXPECT_EQ(nearest(-1.0, 1.0, 0.0), Status::Lower);
}

TEST(NearestTest, Fixed)
{
    EXPECT_EQ(nearest(-3.0, -3.0, 0.0), Status::Lower);
}

TEST(NearestTest, OneSided)
{
    EXPECT_EQ(nearest(-9.0, kInfinity, 0.0), Status::Lower);
    EXPECT_EQ(nearest(-kInfinity, 9.0, 0.0), Status::Upper);
}

TEST(NearestTest, Free)
{
    EXPECT_EQ(nearest(-kInfinity, kInfinity, 5.0), Status::Zero);
}
