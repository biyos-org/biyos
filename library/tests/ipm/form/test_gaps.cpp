#include "ipm/form/gaps.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Index;
using biyos::kInfinity;
using biyos::Real;
using biyos::ipm::gaps;
using biyos::ipm::Side;

const std::vector<Real> kPoint{1.0, 3.0, 5.0};
const std::vector<Real> kBound{0.5, kInfinity, 4.0};
const std::vector<Real> kMultiplier{2.0, 7.0, 3.0};
const std::vector<Index> kFinite{0, 2};

}

TEST(GapTest, Lower)
{
    std::vector<Real> out{9.0, 9.0, 9.0};
    gaps({kPoint, kBound, kMultiplier, kFinite, 1.0}, 0.25, out);
    EXPECT_EQ(out, (std::vector<Real>{0.75, 0.0, 2.75}));
}

TEST(GapTest, Upper)
{
    std::vector<Real> out{9.0, 9.0, 9.0};
    gaps({kBound, kPoint, kMultiplier, kFinite, -1.0}, 0.0, out);
    EXPECT_EQ(out, (std::vector<Real>{1.0, 0.0, 3.0}));
}

TEST(GapTest, Listed)
{
    const std::vector<Index> first{0};
    std::vector<Real> out{9.0, 9.0, 9.0};
    gaps({kPoint, kBound, kMultiplier, first, 1.0}, 0.0, out);
    EXPECT_EQ(out, (std::vector<Real>{1.0, 0.0, 0.0}));
}

TEST(GapTest, Empty)
{
    std::vector<Real> out;
    gaps({{}, {}, {}, {}, 1.0}, 1.0, out);
    EXPECT_TRUE(out.empty());
}
