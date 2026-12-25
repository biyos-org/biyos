#include "presolve/bounds/side.hpp"

#include <gtest/gtest.h>

using biyos::presolve::Side;
using biyos::presolve::side_of;

TEST(SideTest, PositiveFactor)
{
    EXPECT_EQ(side_of(Side::Lower, 0.5), Side::Lower);
    EXPECT_EQ(side_of(Side::Upper, 0.5), Side::Upper);
}

TEST(SideTest, NegativeFactor)
{
    EXPECT_EQ(side_of(Side::Lower, -2.0), Side::Upper);
    EXPECT_EQ(side_of(Side::Upper, -2.0), Side::Lower);
}
