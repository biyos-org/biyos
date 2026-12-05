#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"

#include <gtest/gtest.h>

namespace
{

using biyos::ipm::Iterate;

}

TEST(IterateTest, Sizes)
{
    const Iterate iterate({.variables = 2, .rows = 3, .slacks = 1}, 4);
    EXPECT_EQ(iterate.x.size(), 2U);
    EXPECT_EQ(iterate.s.size(), 1U);
    EXPECT_EQ(iterate.lambda.size(), 3U);
    EXPECT_EQ(iterate.w.size(), 4U);
}
