#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "simplex/dual/bland.hpp"
#include "simplex/ratio/ratio.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <vector>

namespace
{

using biyos::Index;
using biyos::kInfinity;
using biyos::Real;
using biyos::simplex::Limits;
using biyos::simplex::Step;

namespace bland = biyos::simplex::dual::bland;

using Indices = std::vector<Index>;
using Reals = std::vector<Real>;

constexpr Real kSmall = 1e-10;

Step chosen(const Reals &values, const Reals &direction)
{
    const Reals lower(values.size(), 0.0);
    const Reals upper(values.size(), kInfinity);
    const Reals rooms(values.size(), 1e-6);
    const Limits limits{.lower = lower, .upper = upper, .allowances = rooms, .widths = upper};
    return bland::entering(values, direction, limits, kSmall, 4.0);
}

}

TEST(BlandTest, Leaving)
{
    const Indices header{7, 2, 5};
    EXPECT_EQ(bland::leaving(Reals{9.0, 0.0, 1.0}, header), 2);
    EXPECT_EQ(bland::leaving(Reals{9.0, 0.5, 1.0}, header), 1);
    EXPECT_EQ(bland::leaving(Reals{0.0, 0.0, 0.0}, header), std::nullopt);
    EXPECT_EQ(bland::leaving(Reals{}, Indices{}), std::nullopt);
}

TEST(BlandTest, Exact)
{
    const Step step = chosen({3.0, 1.0, 2.0}, {-1.0, -2.0, -4.0});
    EXPECT_EQ(step.block, 1);
    EXPECT_EQ(step.length, 0.5);
    EXPECT_EQ(step.slope, 4.0);
    EXPECT_TRUE(step.flips.empty());
}

TEST(BlandTest, Past)
{
    const Step step = chosen({1.0, -1e-9, 0.0}, {-1.0, -1.0, -8.0});
    EXPECT_EQ(step.block, 1);
    EXPECT_EQ(step.length, 0.0);
}

TEST(BlandTest, Floor)
{
    EXPECT_EQ(chosen({1.0, 0.0}, {-1.0, -1e-11}).block, 0);
    EXPECT_EQ(chosen({1.0, 0.0}, {-1e-3, -1e-11}).block, 1);
    EXPECT_EQ(chosen({1.0, 1.0}, {1.0, 0.0}).block, std::nullopt);
    EXPECT_EQ(chosen({}, {}).block, std::nullopt);
}
