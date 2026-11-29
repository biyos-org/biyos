#include "contract.hpp"
#include "tally.hpp"
#include "tally_table.hpp"

#include "core/options/lookup.hpp"

#include <gtest/gtest.h>

#include <array>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Lookup;
using biyos::test::brick_name;
using biyos::test::Contract;
using biyos::test::kTallyChoice;
using biyos::test::registered;
using biyos::test::Tally;
using biyos::test::user_env;
using biyos::test::UserTally;

constexpr std::array kValues{4, -1, 0, 7, 2, -3};

class TallyTest : public Contract<Tally, user_env>
{
};

}

TEST_P(TallyTest, Count)
{
    const auto brick = made();
    brick->prepare(kValues.size());
    EXPECT_EQ(brick->count(kValues), 3U);
}

TEST_P(TallyTest, Empty)
{
    const auto brick = made();
    brick->prepare(0);
    EXPECT_EQ(brick->count({}), 0U);
}

TEST_P(TallyTest, Repeat)
{
    const auto brick = made();
    brick->prepare(kValues.size());
    EXPECT_EQ(brick->count(kValues), 3U);
    EXPECT_EQ(brick->count(std::span(kValues).first(2)), 1U);
    EXPECT_EQ(brick->count(kValues), 3U);
}

TEST_P(TallyTest, Separate)
{
    const auto first = made();
    const auto second = made();
    first->prepare(kValues.size());
    second->prepare(1);
    EXPECT_EQ(second->count(std::span(kValues).first(1)), 1U);
    EXPECT_EQ(first->count(kValues), 3U);
}

INSTANTIATE_TEST_SUITE_P(Bricks,
                         TallyTest,
                         testing::ValuesIn(registered<Tally, user_env>()),
                         brick_name);

TEST(BrickTest, Listed)
{
    EXPECT_EQ((registered<Tally, user_env>()),
              (std::vector<std::string>{"scan", "sorted", "user"}));
}

TEST(BrickTest, Select)
{
    const auto env = user_env();
    env->options().set_string(kTallyChoice, "user");
    const auto brick = env->registry().select<Tally>(Lookup(env->options()));
    EXPECT_NE(dynamic_cast<UserTally *>(brick.get()), nullptr);
}
