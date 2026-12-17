#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "ipm/form/problem.hpp"
#include "solver/nlp/point.hpp"

#include <gtest/gtest.h>

#include <bit>
#include <cstdint>
#include <vector>

namespace
{

using biyos::kInfinity;
using biyos::Real;
using biyos::ipm::Bounds;
using biyos::solver::nlp::clamp_into;

const std::vector<Real> kLower{0.0, -1.0, -kInfinity};
const std::vector<Real> kUpper{2.0, 1.0, kInfinity};
const Bounds kBox{.lower = kLower, .upper = kUpper, .own = {}};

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
    const std::vector<Real> lower(3, 1.0);
    const std::vector<Real> upper(3, 0.0);
    const Bounds crossed{.lower = lower, .upper = upper, .own = {}};
    std::vector<Real> x{-1.0, 0.5, 2.0};
    clamp_into(crossed, x);
    EXPECT_EQ(bits(x), bits({1.0, 1.0, 1.0}));
}

}
