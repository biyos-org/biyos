#include "linalg/vector/dot.hpp"

#include "core/numbers.hpp"

#include <gtest/gtest.h>

#include <span>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::to_size;
using biyos::linalg::dot;

using Reals = std::vector<Real>;

constexpr Real kHuge = 0x1p60;
constexpr Index kLongest = 13;

}

TEST(DotTest, Lengths)
{
    Reals x;
    Reals y;
    Real want = 0.0;
    EXPECT_EQ(dot(x, y), want);
    for (Index i = 1; i <= kLongest; ++i)
    {
        x.push_back(i);
        y.push_back(i % 2 == 0 ? 2.0 : -3.0);
        want += x.back() * y.back();
        EXPECT_EQ(dot(x, y), want) << i;
    }
}

TEST(DotTest, Sums)
{
    const Reals ones(to_size(kLongest), 1.0);
    const Reals x{kHuge, 1.0, 1.0, 1.0, -kHuge, 1.0, 1.0, 1.0, 1.0};
    EXPECT_EQ(dot(x, std::span(ones).first(x.size())), 7.0);
}
