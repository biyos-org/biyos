#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "simplex/dual/sides.hpp"
#include "simplex/form/form.hpp"
#include "simplex/ratio/ratio.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <span>
#include <vector>

namespace
{

using biyos::kInfinity;
using biyos::Real;
using biyos::to_index;
using biyos::basis::Status;
using biyos::simplex::Bounds;
using biyos::simplex::Kind;
using biyos::simplex::Limits;
using biyos::simplex::dual::held;
using biyos::simplex::dual::seated;
using biyos::simplex::dual::Sides;
using biyos::simplex::dual::value_at;
using biyos::simplex::dual::violation;

using Reals = std::vector<Real>;

const Bounds kFive{
    .lower = {2.0, -1.0, 3.0, -kInfinity, -kInfinity},
    .upper = {2.0, 4.0, kInfinity, 5.0, kInfinity},
    .allowances = {},
};

Reals copy_of(std::span<const Real> values)
{
    return {values.begin(), values.end()};
}

}

TEST(SideTest, Seated)
{
    for (const Real d : {-1.0, 0.0, 1.0})
    {
        for (const Status side : {Status::Lower, Status::Upper, Status::Zero})
        {
            EXPECT_EQ(seated(Kind::Fixed, side, d), Status::Lower);
            EXPECT_EQ(seated(Kind::Lower, side, d), Status::Lower);
            EXPECT_EQ(seated(Kind::Upper, side, d), Status::Upper);
            EXPECT_EQ(seated(Kind::Free, side, d), Status::Zero);
        }
        EXPECT_EQ(seated(Kind::Boxed, Status::Lower, d), d < 0.0 ? Status::Upper : Status::Lower);
        EXPECT_EQ(seated(Kind::Boxed, Status::Upper, d), d > 0.0 ? Status::Lower : Status::Upper);
    }
    EXPECT_EQ(seated(Kind::Boxed, Status::Zero, 0.0), Status::Lower);
}

TEST(SideTest, Violation)
{
    EXPECT_EQ(violation(held(Kind::Boxed, Status::Lower), -2.0), 2.0);
    EXPECT_EQ(violation(held(Kind::Boxed, Status::Lower), 2.0), 0.0);
    EXPECT_EQ(violation(held(Kind::Boxed, Status::Upper), -2.0), 0.0);
    EXPECT_EQ(violation(held(Kind::Boxed, Status::Upper), 2.0), 2.0);
    EXPECT_EQ(violation(held(Kind::Fixed, Status::Lower), -2.0), 0.0);
    EXPECT_EQ(violation(held(Kind::Lower, Status::Lower), -2.0), 2.0);
    EXPECT_EQ(violation(held(Kind::Upper, Status::Upper), 2.0), 2.0);
    EXPECT_EQ(violation(held(Kind::Free, Status::Zero), 2.0), 2.0);
    EXPECT_EQ(violation(held(Kind::Free, Status::Zero), -2.0), 2.0);
}

TEST(SideTest, Resting)
{
    EXPECT_EQ(value_at(kFive, 1, Status::Lower), -1.0);
    EXPECT_EQ(value_at(kFive, 1, Status::Upper), 4.0);
    EXPECT_EQ(value_at(kFive, 4, Status::Zero), 0.0);
}

TEST(SideTest, Limits)
{
    const std::vector<Status> statuses{Status::Lower,
                                       Status::Lower,
                                       Status::Lower,
                                       Status::Upper,
                                       Status::Zero};
    Sides sides(5);
    for (std::size_t j = 0; j < statuses.size(); ++j)
    {
        sides.seat(kFive, to_index(j), statuses[j], 0.5);
    }
    const Limits limits = sides.limits();
    EXPECT_EQ(copy_of(limits.lower), Reals({-kInfinity, 0.0, 0.0, -kInfinity, 0.0}));
    EXPECT_EQ(copy_of(limits.upper), Reals({kInfinity, kInfinity, kInfinity, 0.0, 0.0}));
    EXPECT_EQ(copy_of(limits.widths), Reals({0.0, 5.0, kInfinity, kInfinity, kInfinity}));
    EXPECT_EQ(copy_of(limits.allowances), Reals(5, 0.5));
    sides.seat(kFive, 1, Status::Upper, 0.25);
    EXPECT_EQ(sides.limits().lower[1], -kInfinity);
    EXPECT_EQ(sides.limits().upper[1], 0.0);
    EXPECT_EQ(sides.limits().allowances[1], 0.25);
}
