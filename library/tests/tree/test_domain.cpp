#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "failure.hpp"
#include "tree/domain.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <span>

using biyos::Error;
using biyos::ErrorKind;
using biyos::identical;
using biyos::Real;
using biyos::test::failure;
using biyos::tree::Box;
using biyos::tree::Change;
using biyos::tree::Side;

namespace
{

constexpr Real kInf = std::numeric_limits<Real>::infinity();
constexpr std::array<Real, 3> kLower{-0.0, -kInf, 1.0};
constexpr std::array<Real, 3> kUpper{4.0, kInf, 1.0};

bool at_root(const Box &box)
{
    return std::ranges::equal(box.lower(), kLower, identical) &&
           std::ranges::equal(box.upper(), kUpper, identical);
}

std::optional<ErrorKind> refusal(Box &box, std::span<const Change> changes)
{
    try
    {
        box.apply(changes);
    }
    catch (const Error &error)
    {
        return error.kind();
    }
    return std::nullopt;
}

}

TEST(DomainTest, UndoRestores)
{
    Box box(kLower, kUpper);
    const std::array<Change, 4> changes{{
        {.column = 0, .side = Side::Lower, .value = 0.0},
        {.column = 1, .side = Side::Upper, .value = 3.0},
        {.column = 1, .side = Side::Upper, .value = -2.0},
        {.column = 2, .side = Side::Lower, .value = 1.0},
    }};
    box.apply(changes);
    EXPECT_TRUE(identical(box.lower()[0], 0.0));
    EXPECT_TRUE(identical(box.upper()[1], -2.0));
    box.undo(2);
    EXPECT_TRUE(identical(box.upper()[1], 3.0));
    box.undo(2);
    EXPECT_TRUE(at_root(box));
}

TEST(DomainTest, LooseningRefused)
{
    Box box(kLower, kUpper);
    const std::array<Change, 2> lower{{
        {.column = 0, .side = Side::Lower, .value = 1.0},
        {.column = 0, .side = Side::Lower, .value = 0.5},
    }};
    EXPECT_EQ(refusal(box, lower), ErrorKind::Internal);
    EXPECT_TRUE(at_root(box));
    const std::array<Change, 1> upper{{{.column = 2, .side = Side::Upper, .value = 2.0}}};
    EXPECT_EQ(refusal(box, upper), ErrorKind::Internal);
    EXPECT_TRUE(at_root(box));
}

TEST(DomainTest, SmallLoosening)
{
    Box box(kLower, kUpper);
    const std::array<Change, 1> changes{{{.column = 2, .side = Side::Upper, .value = 1e9}}};
    EXPECT_EQ(failure([&] { box.apply(changes); }),
              "internal error: tree box: upper bound of column 2 loosened to 1e+09");
    const std::array<Change, 1> tiny{{{.column = 0, .side = Side::Lower, .value = -1e-9}}};
    EXPECT_EQ(failure([&] { box.apply(tiny); }),
              "internal error: tree box: lower bound of column 0 loosened to -1e-09");
}

TEST(DomainTest, NaNRefused)
{
    Box box(kLower, kUpper);
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    const std::array<Change, 1> changes{{{.column = 1, .side = Side::Lower, .value = nan}}};
    EXPECT_EQ(refusal(box, changes), ErrorKind::Internal);
    EXPECT_TRUE(at_root(box));
}

TEST(DomainTest, ColumnRefused)
{
    Box box(kLower, kUpper);
    const std::array<Change, 1> changes{{{.column = 3, .side = Side::Lower, .value = 0.0}}};
    EXPECT_EQ(refusal(box, changes), ErrorKind::Internal);
    EXPECT_THROW(box.undo(1), Error);
}
