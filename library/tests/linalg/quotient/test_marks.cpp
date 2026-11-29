#include "linalg/quotient/marks.hpp"

#include <gtest/gtest.h>

using biyos::linalg::quotient::Marks;

TEST(MarkTest, Renew)
{
    Marks marks;
    marks.prepare(3);
    EXPECT_FALSE(marks.has(0));
    marks.set(1);
    EXPECT_TRUE(marks.has(1));
    EXPECT_FALSE(marks.has(2));
    marks.renew();
    EXPECT_FALSE(marks.has(1));
    marks.set(2);
    EXPECT_TRUE(marks.has(2));
}

TEST(MarkTest, Prepare)
{
    Marks marks;
    marks.prepare(2);
    marks.set(0);
    marks.prepare(2);
    EXPECT_FALSE(marks.has(0));
}
