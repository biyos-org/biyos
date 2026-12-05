#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/triangle/triangle.hpp"
#include "io/cbf/coordinates.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <random>

using biyos::identical;
using biyos::kLargest;
using biyos::kTiniest;
using biyos::Real;
using biyos::cbf::doubled;
using biyos::cbf::halvable;
using biyos::cbf::halved;
using biyos::triangle::Cell;

namespace
{

constexpr Cell kCorner{.row = 0, .column = 0};
constexpr Cell kSide{.row = 2, .column = 1};
constexpr int kDraws = 200000;

Real drawn(std::mt19937_64 &engine)
{
    std::uniform_real_distribution<Real> mantissa(-1.0, 1.0);
    std::uniform_int_distribution<int> exponent(-1000, 1000);
    return std::ldexp(mantissa(engine), exponent(engine));
}

}

TEST(CoordinateTest, Halves)
{
    EXPECT_TRUE(identical(doubled(kCorner, 3.0), 3.0));
    EXPECT_TRUE(identical(halved(kCorner, 3.0), 3.0));
    EXPECT_TRUE(identical(doubled(kSide, 3.0), 6.0));
    EXPECT_TRUE(identical(halved(kSide, 3.0), 1.5));
}

TEST(CoordinateTest, Halvable)
{
    EXPECT_TRUE(halvable(3.0));
    EXPECT_TRUE(halvable(0.0));
    EXPECT_TRUE(halvable(kLargest));
    EXPECT_TRUE(halvable(2.0 * kTiniest));
    EXPECT_TRUE(halvable(-6.0 * kTiniest));
    EXPECT_FALSE(halvable(kTiniest));
    EXPECT_FALSE(halvable(3.0 * kTiniest));
    EXPECT_FALSE(halvable(-3.0 * kTiniest));
}

TEST(CoordinateTest, RoundTrip)
{
    std::mt19937_64 engine(5);
    for (int k = 0; k < kDraws; ++k)
    {
        const Real value = drawn(engine);
        EXPECT_TRUE(identical(halved(kSide, doubled(kSide, value)), value)) << value;
        EXPECT_TRUE(halvable(doubled(kSide, value))) << value;
    }
}
