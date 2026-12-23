#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"

#include <gtest/gtest.h>

#include <optional>

namespace
{

using biyos::Box;
using biyos::Env;
using biyos::Fork;
using biyos::hull;
using biyos::identical;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Tolerances;
using biyos::VariableKind;

constexpr Real kIntTol = 1e-5;

class KindTest : public testing::Test
{
  protected:
    KindTest() : options_(env_), tolerances_(Lookup(options_)) {}

    std::optional<Box> integer(Real lower, Real upper) const
    {
        return hull(VariableKind::Integer, lower, upper, tolerances_);
    }

    bool holds(VariableKind kind, Real value) const
    {
        return biyos::holds(kind, value, tolerances_);
    }

    std::optional<Fork> fork_of(VariableKind kind, Real value) const
    {
        return biyos::fork_of(kind, value, tolerances_);
    }

    Env env_;
    Options options_;
    Tolerances tolerances_;
};

}

TEST_F(KindTest, Rounds)
{
    const std::optional<Box> box = integer(0.2, 3.9);
    ASSERT_TRUE(box.has_value());
    EXPECT_TRUE(identical(box->lower, 1.0));
    EXPECT_TRUE(identical(box->upper, 3.0));
}

TEST_F(KindTest, WithinTolerance)
{
    const std::optional<Box> box = integer(2.0 - kIntTol / 2.0, 3.0 + kIntTol / 2.0);
    ASSERT_TRUE(box.has_value());
    EXPECT_TRUE(identical(box->lower, 2.0));
    EXPECT_TRUE(identical(box->upper, 3.0));
    const std::optional<Box> inner = integer(2.0 + kIntTol / 2.0, 3.0 - kIntTol / 2.0);
    ASSERT_TRUE(inner.has_value());
    EXPECT_TRUE(identical(inner->lower, 2.0));
    EXPECT_TRUE(identical(inner->upper, 3.0));
}

TEST_F(KindTest, Outside)
{
    const std::optional<Box> box = integer(2.0 + 2.0 * kIntTol, 4.0 - 2.0 * kIntTol);
    ASSERT_TRUE(box.has_value());
    EXPECT_TRUE(identical(box->lower, 3.0));
    EXPECT_TRUE(identical(box->upper, 3.0));
    EXPECT_FALSE(integer(2.0 + 2.0 * kIntTol, 3.0 - 2.0 * kIntTol).has_value());
}

TEST_F(KindTest, Empty)
{
    EXPECT_FALSE(integer(0.3, 0.7).has_value());
}

TEST_F(KindTest, Infinite)
{
    const std::optional<Box> box = integer(-kInfinity, kInfinity);
    ASSERT_TRUE(box.has_value());
    EXPECT_TRUE(identical(box->lower, -kInfinity));
    EXPECT_TRUE(identical(box->upper, kInfinity));
}

TEST_F(KindTest, Binary)
{
    const std::optional<Box> wide = hull(VariableKind::Binary, -2.5, 5.5, tolerances_);
    ASSERT_TRUE(wide.has_value());
    EXPECT_TRUE(identical(wide->lower, 0.0));
    EXPECT_TRUE(identical(wide->upper, 1.0));
    const std::optional<Box> free = hull(VariableKind::Binary, -kInfinity, kInfinity, tolerances_);
    ASSERT_TRUE(free.has_value());
    EXPECT_TRUE(identical(free->lower, 0.0));
    EXPECT_TRUE(identical(free->upper, 1.0));
    EXPECT_FALSE(hull(VariableKind::Binary, 1.5, 2.0, tolerances_).has_value());
}

TEST_F(KindTest, NegativeZero)
{
    const std::optional<Box> box = integer(-0.3, 0.2);
    ASSERT_TRUE(box.has_value());
    EXPECT_TRUE(identical(box->lower, box->upper));
    EXPECT_TRUE(identical(box->lower, 0.0));
    const std::optional<Box> signed_zero = integer(-0.0, -0.0);
    ASSERT_TRUE(signed_zero.has_value());
    EXPECT_TRUE(identical(signed_zero->lower, signed_zero->upper));
    const std::optional<Box> binary = hull(VariableKind::Binary, -0.3, 0.2, tolerances_);
    ASSERT_TRUE(binary.has_value());
    EXPECT_TRUE(identical(binary->lower, binary->upper));
}

TEST_F(KindTest, Unchanged)
{
    for (const VariableKind kind :
         {VariableKind::Continuous, VariableKind::SemiContinuous, VariableKind::SemiInteger})
    {
        const std::optional<Box> box = hull(kind, 0.3, 0.7, tolerances_);
        ASSERT_TRUE(box.has_value());
        EXPECT_TRUE(identical(box->lower, 0.3));
        EXPECT_TRUE(identical(box->upper, 0.7));
    }
}

TEST_F(KindTest, Holds)
{
    EXPECT_TRUE(holds(VariableKind::Continuous, 0.3));
    EXPECT_TRUE(holds(VariableKind::Integer, 2.0 + kIntTol / 2.0));
    EXPECT_TRUE(holds(VariableKind::Integer, -7.0));
    EXPECT_FALSE(holds(VariableKind::Integer, 2.5));
    EXPECT_FALSE(holds(VariableKind::Integer, 2.0 + 2.0 * kIntTol));
    EXPECT_TRUE(holds(VariableKind::Binary, 0.0));
    EXPECT_TRUE(holds(VariableKind::Binary, 1.0 - kIntTol / 2.0));
    EXPECT_FALSE(holds(VariableKind::Binary, 2.0));
    EXPECT_FALSE(holds(VariableKind::Binary, -1.0));
    EXPECT_FALSE(holds(VariableKind::Binary, 0.5));
    EXPECT_FALSE(holds(VariableKind::SemiContinuous, 0.0));
    EXPECT_FALSE(holds(VariableKind::SemiInteger, 0.0));
}

TEST_F(KindTest, Fork)
{
    const std::optional<Fork> integer = fork_of(VariableKind::Integer, 2.4);
    ASSERT_TRUE(integer.has_value());
    EXPECT_TRUE(identical(integer->below, 2.0));
    EXPECT_TRUE(identical(integer->above, 3.0));
    const std::optional<Fork> negative = fork_of(VariableKind::Integer, -0.4);
    ASSERT_TRUE(negative.has_value());
    EXPECT_TRUE(identical(negative->below, -1.0));
    EXPECT_TRUE(identical(negative->above, 0.0));
    const std::optional<Fork> binary = fork_of(VariableKind::Binary, 0.3);
    ASSERT_TRUE(binary.has_value());
    EXPECT_TRUE(identical(binary->below, 0.0));
    EXPECT_TRUE(identical(binary->above, 1.0));
    EXPECT_FALSE(fork_of(VariableKind::Integer, 3.0 + kIntTol / 2.0).has_value());
    EXPECT_FALSE(fork_of(VariableKind::Binary, 1.0).has_value());
    EXPECT_FALSE(fork_of(VariableKind::Binary, 1.3).has_value());
    EXPECT_FALSE(fork_of(VariableKind::Binary, -0.3).has_value());
    EXPECT_FALSE(fork_of(VariableKind::Integer, kInfinity).has_value());
    EXPECT_FALSE(fork_of(VariableKind::Integer, -kInfinity).has_value());
    EXPECT_FALSE(fork_of(VariableKind::Continuous, 0.5).has_value());
    EXPECT_FALSE(fork_of(VariableKind::SemiContinuous, 0.5).has_value());
    EXPECT_FALSE(fork_of(VariableKind::SemiInteger, 0.5).has_value());
}
