#include "linalg/vector/draw.hpp"

#include "core/numbers.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <random>
#include <vector>

namespace
{

using biyos::Real;
using biyos::linalg::draw;
using biyos::linalg::drawn;

using Reals = std::vector<Real>;

constexpr std::size_t kDraws = 1000;

}

TEST(DrawTest, Unit)
{
    std::mt19937_64 draws(1);
    Real least = 1.0;
    Real most = 0.0;
    for (std::size_t k = 0; k < kDraws; ++k)
    {
        const Real value = drawn(draws);
        least = (std::min)(least, value);
        most = (std::max)(most, value);
    }
    EXPECT_GE(least, 0.0);
    EXPECT_LT(least, 0.01);
    EXPECT_GT(most, 0.99);
    EXPECT_LT(most, 1.0);
}

TEST(DrawTest, Spread)
{
    constexpr Real kLargest = 3.0;
    std::mt19937_64 draws(1);
    Reals values(kDraws);
    draw(draws, values, kLargest);
    const auto [least, most] = std::ranges::minmax(values);
    EXPECT_GE(least, -kLargest);
    EXPECT_LT(least, -0.98 * kLargest);
    EXPECT_GT(most, 0.98 * kLargest);
    EXPECT_LT(most, kLargest);
}

TEST(DrawTest, Repeated)
{
    std::mt19937_64 one(7);
    std::mt19937_64 other(7);
    Reals values(3);
    draw(one, values, 1.0);
    for (const Real value : values)
    {
        EXPECT_EQ(value, 2.0 * drawn(other) - 1.0);
    }
}
