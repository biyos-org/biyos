#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "harness.hpp"
#include "points.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <span>

namespace
{

using biyos::ConeKind;
using biyos::Real;
using biyos::Tolerances;
using biyos::test::drawn;
using biyos::test::Engine;
using biyos::test::Harness;
using biyos::test::interior_of;
using biyos::test::kDraws;
using biyos::test::kShapes;
using biyos::test::label;
using biyos::test::moved;
using biyos::test::Reals;
using biyos::test::Shape;

constexpr Real kShift = 1e-6;

Real positive(Real value)
{
    return (std::max)(0.0, value);
}

Real reference_margin(ConeKind kind, std::span<const Real> u)
{
    switch (kind)
    {
    case ConeKind::Nonnegative:
        return positive(-*std::ranges::min_element(u));
    case ConeKind::SecondOrder:
    case ConeKind::Rotated:
    case ConeKind::Exponential:
    case ConeKind::DualExponential:
    case ConeKind::Power:
    case ConeKind::DualPower:
    case ConeKind::Semidefinite:
        break;
    }
    return std::nan("");
}

}

TEST(MarginTest, Definition)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(15);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals u = drawn(shape.dimension, engine);
            const Real expected = reference_margin(shape.kind, u);
            EXPECT_TRUE(tolerances.compares_equal(harness.margin(u), expected));
        }
    }
}

TEST(MarginTest, Shift)
{
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        const Reals e = harness.axis();
        Engine engine(16);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals u = drawn(shape.dimension, engine);
            const Real margin = harness.margin(u);
            EXPECT_GE(margin, 0.0);
            EXPECT_TRUE(harness.interior(moved(u, e, margin + kShift)));
            if (margin > kShift)
            {
                EXPECT_FALSE(harness.interior(moved(u, e, margin - kShift)));
            }
        }
    }
}

TEST(MarginTest, Interior)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(17);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            EXPECT_TRUE(tolerances.is_zero(harness.margin(interior_of(shape, engine))));
        }
    }
}

TEST(MarginTest, Nan)
{
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(18);
        Reals u = interior_of(shape, engine);
        u.back() = std::nan("");
        EXPECT_TRUE(std::isnan(harness.margin(u)));
    }
}
