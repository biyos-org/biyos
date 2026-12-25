#include "cones/cone.hpp"
#include "cones/kinds.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"

#include <gtest/gtest.h>

#include <array>
#include <limits>

namespace
{

using biyos::ConeKind;
using biyos::Error;
using biyos::ErrorKind;
using biyos::Index;
using biyos::Offset;
using biyos::cones::dual;
using biyos::cones::make;

constexpr Index kLongest = (std::numeric_limits<Index>::max)();

struct Pair
{
    ConeKind kind;
    ConeKind dual;
};

constexpr std::array kPairs{
    Pair{.kind = ConeKind::Nonnegative, .dual = ConeKind::Nonnegative},
    Pair{.kind = ConeKind::SecondOrder, .dual = ConeKind::SecondOrder},
    Pair{.kind = ConeKind::Rotated, .dual = ConeKind::Rotated},
    Pair{.kind = ConeKind::Exponential, .dual = ConeKind::DualExponential},
    Pair{.kind = ConeKind::DualExponential, .dual = ConeKind::Exponential},
    Pair{.kind = ConeKind::Power, .dual = ConeKind::DualPower},
    Pair{.kind = ConeKind::DualPower, .dual = ConeKind::Power},
    Pair{.kind = ConeKind::Semidefinite, .dual = ConeKind::Semidefinite},
};

constexpr std::array kUnsupported{
    ConeKind::Power,
    ConeKind::DualPower,
    ConeKind::Semidefinite,
};

ErrorKind refusal_of(ConeKind kind)
{
    try
    {
        make(kind, 3);
    }
    catch (const Error &error)
    {
        return error.kind();
    }
    return ErrorKind::Internal;
}

}

TEST(MakeTest, Dimension)
{
    EXPECT_EQ(make(ConeKind::Nonnegative, 4)->dimension(), 4);
    EXPECT_EQ(make(ConeKind::SecondOrder, 3)->dimension(), 3);
    EXPECT_EQ(make(ConeKind::Rotated, 5)->dimension(), 5);
    EXPECT_EQ(make(ConeKind::Exponential, 3)->dimension(), 3);
    EXPECT_EQ(make(ConeKind::DualExponential, 3)->dimension(), 3);
}

TEST(MakeTest, Scratch)
{
    EXPECT_EQ(make(ConeKind::Nonnegative, kLongest)->scratch_size(), kLongest);
    EXPECT_EQ(make(ConeKind::SecondOrder, kLongest)->scratch_size(), 2 * Offset{kLongest});
    EXPECT_EQ(make(ConeKind::Rotated, kLongest)->scratch_size(), 2 * Offset{kLongest});
    EXPECT_EQ(make(ConeKind::Exponential, 3)->scratch_size(), 3);
}

TEST(MakeTest, Unsupported)
{
    for (const ConeKind kind : kUnsupported)
    {
        EXPECT_EQ(refusal_of(kind), ErrorKind::Unsupported) << static_cast<int>(kind);
    }
}

TEST(DualTest, Kinds)
{
    for (const Pair &pair : kPairs)
    {
        EXPECT_EQ(dual(pair.kind), pair.dual) << static_cast<int>(pair.kind);
    }
}
