#include "core/env/mode.hpp"

#include "direction.hpp"
#include "underflow.hpp"

#include <gtest/gtest.h>

#include <cfenv>
#include <cstdint>

namespace
{

using biyos::Mode;
using biyos::test::control_word;
using biyos::test::Direction;
using biyos::test::Flipped;
using biyos::test::flushes_operands;
using biyos::test::flushes_results;
using biyos::test::kFlushedOperands;
using biyos::test::kFlushedResults;
using biyos::test::kInexactTrap;
using biyos::test::rounds_up;

void raise_division() noexcept
{
    const volatile double zero = 0.0;
    [[maybe_unused]] const volatile double raised = 1.0 / zero;
}

Mode upward() noexcept
{
    const Direction direction(FE_UPWARD);
    return Mode::current();
}

class ModeTest : public testing::Test
{
  protected:
    ModeTest() { std::feclearexcept(FE_ALL_EXCEPT); }
    ~ModeTest() override
    {
        usual_.apply();
        std::feclearexcept(FE_ALL_EXCEPT);
    }

    const Mode usual_ = Mode::current();
};

TEST_F(ModeTest, Applied)
{
    const Mode mode = upward();
    ASSERT_FALSE(rounds_up());
    mode.apply();
    EXPECT_TRUE(rounds_up());
    usual_.apply();
    EXPECT_FALSE(rounds_up());
}

TEST_F(ModeTest, Default)
{
    const Direction direction(FE_UPWARD);
    const Flipped flushing(kFlushedResults | kFlushedOperands);
    Mode().apply();
    EXPECT_FALSE(rounds_up());
    EXPECT_FALSE(flushes_results());
    EXPECT_FALSE(flushes_operands());
}

TEST_F(ModeTest, TrapsLeftBehind)
{
    const std::uint64_t kept = control_word() & kInexactTrap;
    Mode mode;
    {
        const Flipped trapping(kInexactTrap);
        mode = Mode::current();
    }
    mode.apply();
    EXPECT_EQ(control_word() & kInexactTrap, kept);
}

TEST_F(ModeTest, FlagsLeftBehind)
{
    raise_division();
    const Mode mode = Mode::current();
    std::feclearexcept(FE_ALL_EXCEPT);
    mode.apply();
    EXPECT_EQ(std::fetestexcept(FE_DIVBYZERO), 0);
}

TEST_F(ModeTest, FlagsKept)
{
    raise_division();
    usual_.apply();
    EXPECT_NE(std::fetestexcept(FE_DIVBYZERO), 0);
}

}
