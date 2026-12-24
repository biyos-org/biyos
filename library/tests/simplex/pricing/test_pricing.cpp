#include "contract.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "environment.hpp"
#include "simplex/pricing/pricing.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <optional>
#include <vector>

namespace
{

using biyos::Index;
using biyos::kInfinity;
using biyos::Real;
using biyos::to_index;
using biyos::simplex::Pricing;
using biyos::test::brick_name;
using biyos::test::Contract;
using biyos::test::registered;
using biyos::test::simplex_env;

using Reals = std::vector<Real>;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

class PricingTest : public Contract<Pricing, simplex_env>
{
  protected:
    std::optional<Index> selected(const Reals &infeasibilities) const
    {
        const auto brick = made();
        brick->reset(to_index(infeasibilities.size()));
        return brick->select(infeasibilities);
    }
};

}

TEST_P(PricingTest, Largest)
{
    EXPECT_EQ(selected({0.5, 2.0, 1.0, 0.0}), 1);
}

TEST_P(PricingTest, Tie)
{
    EXPECT_EQ(selected({1.0, 3.0, 3.0, 2.0}), 1);
}

TEST_P(PricingTest, One)
{
    EXPECT_EQ(selected({0.0, 0.0, 5.0}), 2);
}

TEST_P(PricingTest, None)
{
    EXPECT_EQ(selected({0.0, 0.0, 0.0}), std::nullopt);
    EXPECT_EQ(selected({}), std::nullopt);
}

TEST_P(PricingTest, Infinite)
{
    EXPECT_EQ(selected({1.0, kInfinity, 2.0}), 1);
}

TEST_P(PricingTest, Nan)
{
    EXPECT_EQ(selected({kNan, 1.0}), 1);
    EXPECT_EQ(selected({kNan}), std::nullopt);
}

TEST_P(PricingTest, Unit)
{
    const auto brick = made();
    brick->reset(3);
    EXPECT_EQ(Reals(brick->weights().begin(), brick->weights().end()), Reals(3, 1.0));
    brick->reset(0);
    EXPECT_TRUE(brick->weights().empty());
}

INSTANTIATE_TEST_SUITE_P(Bricks,
                         PricingTest,
                         testing::ValuesIn(registered<Pricing, simplex_env>()),
                         brick_name);
