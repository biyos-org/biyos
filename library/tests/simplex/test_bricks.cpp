#include "contract.hpp"
#include "environment.hpp"
#include "simplex/pricing/pricing.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{

using biyos::simplex::Pricing;
using biyos::test::registered;
using biyos::test::simplex_env;

using Names = std::vector<std::string>;

}

TEST(BrickTest, Listed)
{
    EXPECT_EQ((registered<Pricing, simplex_env>()), Names{"dse"});
}
