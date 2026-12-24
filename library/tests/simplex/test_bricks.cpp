#include "contract.hpp"
#include "environment.hpp"
#include "simplex/pricing/pricing.hpp"
#include "simplex/ratio/ratio.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{

using biyos::simplex::Pricing;
using biyos::simplex::Ratio;
using biyos::test::registered;
using biyos::test::simplex_env;

using Names = std::vector<std::string>;

}

TEST(BrickTest, Listed)
{
    EXPECT_EQ((registered<Pricing, simplex_env>()), Names{"dse"});
    EXPECT_EQ((registered<Ratio, simplex_env>()), Names{"flip"});
}
