#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::ipm::Iterate;
using Reals = std::vector<biyos::Real>;

}

TEST(IterateTest, Sizes)
{
    const Iterate iterate({.variables = 2, .rows = 3, .slacks = 1}, 4);
    EXPECT_EQ(iterate.x.size(), 2U);
    EXPECT_EQ(iterate.s.size(), 1U);
    EXPECT_EQ(iterate.lambda.size(), 3U);
    EXPECT_EQ(iterate.w.size(), 4U);
}

TEST(IterateTest, Move)
{
    Iterate iterate({.variables = 2, .rows = 1, .slacks = 1}, 2);
    iterate.x = {1.0, 2.0};
    iterate.s = {3.0};
    iterate.lambda = {-1.0};
    iterate.w = {4.0, 5.0};
    Iterate direction = iterate;
    direction.x = {2.0, -4.0};
    direction.s = {8.0};
    direction.lambda = {4.0};
    direction.w = {-8.0, 16.0};
    move(iterate, direction, {.primal = 0.5, .rows = 0.125, .bounds = 0.25});
    EXPECT_EQ(iterate.x, (Reals{2.0, 0.0}));
    EXPECT_EQ(iterate.s, (Reals{7.0}));
    EXPECT_EQ(iterate.lambda, (Reals{-0.5}));
    EXPECT_EQ(iterate.w, (Reals{2.0, 9.0}));
}
