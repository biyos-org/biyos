#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "ipm/form/form.hpp"
#include "solver/nlp/point.hpp"

#include <gtest/gtest.h>

#include <bit>
#include <cstdint>
#include <vector>

namespace
{

using biyos::kInfinity;
using biyos::Real;
using biyos::ipm::Box;
using biyos::solver::nlp::clamp_into;

const Box kBox{.lower = {0.0, -1.0, -kInfinity}, .upper = {2.0, 1.0, kInfinity}};

std::vector<std::uint64_t> bits(const std::vector<Real> &values)
{
    std::vector<std::uint64_t> words;
    for (const Real value : values)
    {
        words.push_back(std::bit_cast<std::uint64_t>(value));
    }
    return words;
}

TEST(PointTest, Below)
{
    std::vector<Real> x{-1e-10, -1.5, -1e300};
    clamp_into(kBox, x);
    EXPECT_EQ(bits(x), bits({0.0, -1.0, -1e300}));
}

TEST(PointTest, Above)
{
    std::vector<Real> x{2.0 + 1e-10, 3.0, 1e300};
    clamp_into(kBox, x);
    EXPECT_EQ(bits(x), bits({2.0, 1.0, 1e300}));
}

TEST(PointTest, Inside)
{
    const std::vector<Real> inside{0.1 + 0.2, -0.0, 7.0 / 3.0};
    std::vector<Real> x = inside;
    clamp_into(kBox, x);
    EXPECT_EQ(bits(x), bits(inside));
}

TEST(PointTest, Crossed)
{
    const Box crossed{.lower = {1.0, 1.0, 1.0}, .upper = {0.0, 0.0, 0.0}};
    std::vector<Real> x{-1.0, 0.5, 2.0};
    clamp_into(crossed, x);
    EXPECT_EQ(bits(x), bits({1.0, 1.0, 1.0}));
}

}
