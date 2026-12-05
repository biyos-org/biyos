#include "core/numbers.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/utils/nonfinite.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <vector>

namespace
{

using biyos::Real;
using biyos::ipm::Iterate;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kInfinity = std::numeric_limits<Real>::infinity();

Iterate iterate()
{
    Iterate iterate({.variables = 1, .rows = 1, .slacks = 1}, 1);
    iterate.x = {1.0};
    iterate.s = {2.0};
    iterate.lambda = {3.0};
    iterate.w = {4.0};
    return iterate;
}

}

TEST(NonfiniteTest, Defined)
{
    EXPECT_TRUE(defined(iterate()));
    for (std::vector<Real> Iterate::*part :
         {&Iterate::x, &Iterate::s, &Iterate::lambda, &Iterate::w})
    {
        for (const Real value : {kNan, kInfinity})
        {
            Iterate broken = iterate();
            (broken.*part)[0] = value;
            EXPECT_FALSE(defined(broken));
        }
    }
}
