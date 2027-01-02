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

TEST(DotTest, Rows)
{
    const Reals y{1.0, kHuge, 3.0, -kHuge, 5.0, 7.0, 11.0};
    const std::vector<Index> rows{1, 6, 0, 2, 3, 5, 4};
    const Reals x{1.0, 1.0, 2.0, 1.0, 1.0, 3.0, 1.0};
    Reals gathered;
    for (const Index row : rows)
    {
        gathered.push_back(y[to_size(row)]);
    }
    EXPECT_EQ(dot(x, y, rows), dot(x, gathered));
    EXPECT_EQ(dot(std::span(x).first(2), y, std::span(rows).subspan(5)), 12.0);
    EXPECT_EQ(dot({}, y, {}), 0.0);
}
