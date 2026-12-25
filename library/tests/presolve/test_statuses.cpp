#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "presolve/matrix.hpp"
#include "presolve/statuses.hpp"

#include <gtest/gtest.h>

#include <array>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::basis::Status;
using biyos::presolve::absorb;
using biyos::presolve::kGiven;
using biyos::presolve::Origins;
using biyos::presolve::Range;
using biyos::presolve::Tie;

constexpr Index kFirst = 3;
constexpr Index kSecond = 5;
constexpr Index kThird = 7;
constexpr Range kPinned{.lower = 4.0, .upper = 4.0};
constexpr Range kOpen{.lower = 0.0, .upper = 4.0};
constexpr std::array kFactors{2.0, -2.0};
constexpr std::array kSides{Status::Lower, Status::Upper};

constexpr Origins set_by(Index lower, Index upper) noexcept
{
    return {.lower = {.row = lower, .reach = 0.0}, .upper = {.row = upper, .reach = 0.0}};
}

Status opposite(Status status) noexcept
{
    return status == Status::Lower ? Status::Upper : Status::Lower;
}

Status turned(Status status, Real factor) noexcept
{
    return factor > 0.0 ? status : opposite(status);
}

Status absorbed(Status row, const Tie &tie)
{
    Status record = Status::Basic;
    absorb(row, record, tie);
    EXPECT_EQ(row, Status::Basic);
    return record;
}

}

TEST(AbsorbTest, OwnSide)
{
    const Origins origins = set_by(kFirst, kSecond);
    for (const Real factor : kFactors)
    {
        const Tie first{.row = kFirst, .box = kPinned, .origins = origins, .factor = factor};
        const Tie second{.row = kSecond, .box = kPinned, .origins = origins, .factor = factor};
        for (const Status status : kSides)
        {
            EXPECT_EQ(absorbed(status, first), Status::Lower) << factor;
            EXPECT_EQ(absorbed(status, second), Status::Upper) << factor;
        }
    }
}

TEST(AbsorbTest, OtherOrigins)
{
    const std::array origins{set_by(kFirst, kSecond), set_by(kThird, kThird), kGiven};
    for (const Origins &origin : origins)
    {
        for (const Real factor : kFactors)
        {
            const Tie tie{.row = kThird, .box = kPinned, .origins = origin, .factor = factor};
            for (const Status status : kSides)
            {
                EXPECT_EQ(absorbed(status, tie), turned(status, factor)) << factor;
            }
        }
    }
}

TEST(AbsorbTest, OpenRow)
{
    const Origins origins = set_by(kFirst, kSecond);
    for (const Real factor : kFactors)
    {
        const Tie tie{.row = kSecond, .box = kOpen, .origins = origins, .factor = factor};
        for (const Status status : kSides)
        {
            EXPECT_EQ(absorbed(status, tie), turned(status, factor)) << factor;
        }
    }
}
