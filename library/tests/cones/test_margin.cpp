#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "harness.hpp"
#include "noise.hpp"
#include "points.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <vector>

namespace
{

using biyos::ConeKind;
using biyos::kLargest;
using biyos::Real;
using biyos::Tolerances;
using biyos::test::agrees;
using biyos::test::Depth;
using biyos::test::drawn;
using biyos::test::Engine;
using biyos::test::Harness;
using biyos::test::interior_of;
using biyos::test::kDraws;
using biyos::test::kDualExponential;
using biyos::test::kExponential;
using biyos::test::kShapes;
using biyos::test::label;
using biyos::test::moved;
using biyos::test::norm;
using biyos::test::Reals;
using biyos::test::rounding;
using biyos::test::Shape;

using std::numbers::sqrt2;

constexpr Shape kRotated{.kind = ConeKind::Rotated, .dimension = 3};
constexpr Real kShift = 1e-6;
constexpr std::array kTops{1.0, 1e4, 1e-4};
constexpr std::array kShares{1e-3, 1e-6, 1e-9};
constexpr int kHalvings = 200;

const std::vector<Reals> kSkewed{
    {0.0, 0.0, 1.0},
    {0.0, 1.0, 1e5},
    {-1e5, 1.0, 1e5},
    {0.0, 1e-5, 1.0},
    {1e5, 1e-5, 1.0},
    {-1.0, 5.0, 0.0},
    {-1.0, 1e5, -1e5},
    {1e200, -1.0, 1e3},
    {1e-200, 1.0, -400.0},
    {1.0, 1e-200, -1.0},
    {1e150, 1e150, 1e160},
    {-1e-150, 1e-160, 1e-150},
};

const std::vector<Depth> kDeep{
    {.shape = kRotated, .u = {kLargest, -1.0, 0.0}, .margin = sqrt2},
    {.shape = kRotated, .u = {-1.0, kLargest, 0.0}, .margin = sqrt2},
    {.shape = kRotated, .u = {kLargest, 0.0, 1e150}, .margin = 1e300 / kLargest / sqrt2},
};

Real positive(Real value)
{
    return (std::max)(0.0, value);
}

Real rotated_margin(std::span<const Real> u)
{
    const Real sum = (u[0] + u[1]) / sqrt2;
    const Real difference = (u[0] - u[1]) / sqrt2;
    return positive(std::hypot(difference, norm(u.subspan(2))) - sum);
}

bool exponential_holds(std::span<const Real> u, Real shift)
{
    const Real scale = u[1] + shift;
    return scale > 0.0 && u[0] + shift >= scale * std::exp((u[2] - shift) / scale);
}

bool dual_holds(std::span<const Real> u, Real shift)
{
    const Real scale = shift - u[2];
    return scale > 0.0 && std::numbers::e * (u[0] + shift) >= scale * std::exp(-u[1] / scale);
}

using Holds = bool (*)(std::span<const Real> u, Real shift);

Real least_shift(Holds holds, std::span<const Real> u)
{
    if (holds(u, 0.0))
    {
        return 0.0;
    }
    Real below = 0.0;
    Real above = 1.0;
    while (!holds(u, above))
    {
        below = above;
        above *= 2.0;
    }
    for (int halving = 0; halving < kHalvings; ++halving)
    {
        const Real middle = below + (above - below) / 2.0;
        (holds(u, middle) ? above : below) = middle;
    }
    return above;
}

Real reference_margin(ConeKind kind, std::span<const Real> u)
{
    switch (kind)
    {
    case ConeKind::Nonnegative:
        return positive(-*std::ranges::min_element(u));
    case ConeKind::SecondOrder:
        return positive(norm(u.subspan(1)) - u[0]);
    case ConeKind::Rotated:
        return rotated_margin(u);
    case ConeKind::Exponential:
        return least_shift(exponential_holds, u);
    case ConeKind::DualExponential:
        return least_shift(dual_holds, u);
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

TEST(MarginTest, Tilt)
{
    Harness harness({.kind = ConeKind::Rotated, .dimension = 4});
    for (const Real top : kTops)
    {
        const Real low = 25.0 / top;
        const Real mean = top / (top + low) * low;
        for (const Real share : kShares)
        {
            SCOPED_TRACE(testing::Message() << top << " " << share);
            const Real expected = share * mean;
            const Reals u{(top - expected) / sqrt2, (low - expected) / sqrt2, 3.0, 4.0};
            EXPECT_TRUE(agrees(harness.margin(u), expected, rounding(u.size(), mean)));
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

TEST(MarginTest, Skewed)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : {kExponential, kDualExponential})
    {
        Harness harness(shape);
        for (const Reals &u : kSkewed)
        {
            SCOPED_TRACE(testing::PrintToString(u));
            const Real expected = reference_margin(shape.kind, u);
            const Real margin = harness.margin(u);
            EXPECT_TRUE(tolerances.compares_equal(margin, expected)) << margin << " " << expected;
        }
    }
}

TEST(MarginTest, Deep)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Depth &depth : kDeep)
    {
        SCOPED_TRACE(label(depth.shape) + " " + testing::PrintToString(depth.u));
        const Real margin = Harness(depth.shape).margin(depth.u);
        EXPECT_TRUE(tolerances.compares_equal(margin / depth.margin, 1.0)) << margin;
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
