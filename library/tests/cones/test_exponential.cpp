#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "harness.hpp"
#include "near.hpp"
#include "noise.hpp"
#include "points.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

namespace
{

using biyos::kInfinity;
using biyos::kTiniest;
using biyos::Real;
using biyos::Tolerances;
using biyos::test::agrees;
using biyos::test::dual_exponential_at;
using biyos::test::Engine;
using biyos::test::Harness;
using biyos::test::interior_of;
using biyos::test::kDraws;
using biyos::test::kRatios;
using biyos::test::label;
using biyos::test::magnitude;
using biyos::test::near_point;
using biyos::test::negated;
using biyos::test::Reals;
using biyos::test::rounding;
using biyos::test::Shape;

using std::numbers::e;

constexpr Shape kPrimal = biyos::test::kExponential;
constexpr Shape kDual = biyos::test::kDualExponential;
constexpr std::array kBoth{kPrimal, kDual};
constexpr Real kPrinted = 5e-7;
constexpr Real kLate = 7.1215934013487652e7;
constexpr Real kShallow = 1.4041801372858608e-309;
constexpr Real kSliver = 1.1102231978861671e-16;
constexpr Real kNarrow = 5.5511146638244958e-8;

struct Step
{
    Shape shape;
    Reals u;
    Reals du;
    Real length;
};

const Reals kBrink{1.768120070649351, 1.0, 0.56991687517265788};

const std::vector<Step> kSteps{
    {.shape = kPrimal, .u = {1.0, 1.0, -1.0}, .du = {0.0, 0.0, 1.0}, .length = 1.0},
    {.shape = kPrimal, .u = {1.0, 1.0, -1.0}, .du = {-1.0, 0.0, 0.0}, .length = 1.0 - 1.0 / e},
    {.shape = kPrimal, .u = {1.0, 1.0, -1.0}, .du = {0.0, -1.0, 0.0}, .length = 1.0},
    {.shape = kPrimal, .u = {1.0, 1.0, -1.0}, .du = {1.0, 0.0, -1.0}, .length = kInfinity},
    {.shape = kPrimal, .u = {1.0, 1.0, -1.0}, .du = {e, 1.0, 1.0}, .length = kInfinity},
    {.shape = kDual, .u = {1.0, 0.0, -1.0}, .du = {0.0, 0.0, 1.0}, .length = 1.0},
    {.shape = kDual, .u = {1.0, 0.0, -1.0}, .du = {-1.0, 0.0, 0.0}, .length = 1.0 - 1.0 / e},
    {.shape = kDual, .u = {1.0, 0.0, -1.0}, .du = {0.0, -1.0, 0.0}, .length = 1.0},
    {.shape = kDual, .u = {1.0, 0.0, -1.0}, .du = {0.0, 1.0, 0.0}, .length = kInfinity},
    {.shape = kPrimal, .u = {1e-10, 1e-10, -1e-10}, .du = {1.0, -1e-310, 0.0}, .length = 1e300},
    {.shape = kDual, .u = {1e-10, 0.0, -1e-10}, .du = {1.0, 1e-310, 1e-310}, .length = 1e300},
    {.shape = kPrimal, .u = {1.0, 1e-20, -1e-19}, .du = {1e300, -1e-25, 0.0}, .length = 1e5},
    {.shape = kPrimal, .u = {1.0, 1e-20, -1e-19}, .du = {1e300, -1e-23, 0.0}, .length = 1e3},
    {.shape = kPrimal, .u = {kTiniest, kTiniest, -3.0}, .du = {1.0, kTiniest, 1.0}, .length = 3.0},
    {.shape = kPrimal, .u = {1e-300, 1e-301, -1e-301}, .du = {1.0, 0.0, 1e-306}, .length = kLate},
    {.shape = kPrimal, .u = {1.0, 1.0, -1.0}, .du = {-1.0, 1.0, -1e10}, .length = 1.0},
    {.shape = kPrimal,
     .u = {1.0, 1.0, -0x1p-54},
     .du = {-1.0 - 1e-9, -1.0, 0.0},
     .length = kNarrow},
    {.shape = kPrimal, .u = kBrink, .du = {0.0, 0.0, 1.0}, .length = kSliver},
    {.shape = kDual, .u = {1.0, 9e-20, -1e-20}, .du = {1e300, 1e-25, 1e-25}, .length = 1e5},
    {.shape = kDual, .u = {1.0, 9e-20, -1e-20}, .du = {1e300, 1e-23, 1e-23}, .length = 1e3},
    {.shape = kDual, .u = {kTiniest, 3.0, -kTiniest}, .du = {1.0, -1.0, -kTiniest}, .length = 3.0},
    {.shape = kDual, .u = {1e-300, 0.0, -1e-301}, .du = {1.0, -1e-306, 0.0}, .length = kLate},
};

struct Depth
{
    Shape shape;
    Reals u;
    Real margin;
};

const std::vector<Depth> kDepths{
    {.shape = kPrimal, .u = {-1.0, 0.0, 0.0}, .margin = e / (e - 1.0)},
    {.shape = kPrimal, .u = {0.0, -1.0, 0.0}, .margin = 1.0},
    {.shape = kPrimal, .u = {0.0, 0.0, 1.0}, .margin = 1.0},
    {.shape = kDual, .u = {-1.0, 0.0, 0.0}, .margin = e / (e - 1.0)},
    {.shape = kDual, .u = {0.0, -1.0, 0.0}, .margin = 1.0},
    {.shape = kDual, .u = {0.0, 0.0, 1.0}, .margin = 1.0},
    {.shape = kPrimal, .u = {1e300, -1e-25, 0.0}, .margin = 1e-25},
    {.shape = kPrimal, .u = {1e300, -1e-23, 0.0}, .margin = 1e-23},
    {.shape = kPrimal, .u = {1.0, 0.0, 1e-306}, .margin = kShallow},
    {.shape = kDual, .u = {1e300, 0.0, 1e-30}, .margin = 1e-30},
    {.shape = kDual, .u = {1.0, -1e-306, 0.0}, .margin = kShallow},
};

struct Face
{
    Shape shape;
    Reals u;
};

const std::vector<Face> kFaces{
    {.shape = kPrimal, .u = {0.0, 0.0, 0.0}},
    {.shape = kPrimal, .u = {1.0, 0.0, 0.0}},
    {.shape = kPrimal, .u = {0.0, 0.0, -1.0}},
    {.shape = kPrimal, .u = {1e-300, 0.0, -1e300}},
    {.shape = kPrimal, .u = {1e300, 0.0, -1e-300}},
    {.shape = kDual, .u = {0.0, 0.0, 0.0}},
    {.shape = kDual, .u = {1.0, 0.0, 0.0}},
    {.shape = kDual, .u = {0.0, 1.0, 0.0}},
    {.shape = kDual, .u = {1e-300, 1e300, 0.0}},
    {.shape = kDual, .u = {1e300, 1e-300, 0.0}},
};

constexpr std::array kPlunges{1e-3, 0.1, 1.0, 4.0, 30.0, 1e3};

const std::vector<Reals> kOutside{
    {0.0, 0.0, 0.0},
    {-1.0, -1.0, -1.0},
    {-1.0, 1.0, 1.0},
    {1.0, 1.0, 1.0},
    {0.0, 1.0, -1.0},
    {kInfinity, 1.0, -1.0},
};

const std::vector<Reals> kRefused{
    {1e10, 1e10, -1e-300},
    {4.0 * kTiniest, kTiniest, kTiniest},
};

const std::vector<Reals> kWide{
    {1e300, 1e-300, -1.0},
    {1e-300, 1e300, -1e304},
    {1.0, 1e-10, -1e300},
    {1e-10, 1e200, -1e203},
};

Reals to_primal(std::span<const Real> t)
{
    return {t[0], -t[2], t[2] - t[1]};
}

Reals to_dual(std::span<const Real> t)
{
    return {t[0], -t[1] - t[2], -t[1]};
}

void expect_primal_boundary(const Tolerances &tolerances, std::span<const Real> t)
{
    EXPECT_GT(t[1], 0.0);
    EXPECT_TRUE(tolerances.compares_equal(t[1] * std::exp(t[2] / t[1]) / t[0], 1.0));
}

void expect_dual_boundary(const Tolerances &tolerances, std::span<const Real> t)
{
    EXPECT_LT(t[2], 0.0);
    EXPECT_TRUE(tolerances.compares_equal(-t[2] * std::exp(t[1] / t[2]) / (e * t[0]), 1.0));
}

void expect_returned(Harness &harness, const Tolerances &tolerances, std::span<const Real> u)
{
    ASSERT_TRUE(harness.interior(u));
    const Reals back = harness.conjugate(negated(harness.gradient(u)));
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        EXPECT_TRUE(tolerances.compares_equal(back[k] / u[k], 1.0)) << k << ": " << back[k];
    }
}

}

TEST(ExponentialTest, Map)
{
    const Tolerances tolerances = biyos::test::tolerances();
    Engine engine(51);
    for (const Real ratio : kRatios)
    {
        SCOPED_TRACE(ratio);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals u = near_point(kPrimal, {.gap = 0.0, .ratio = ratio}, engine);
            const Reals w = near_point(kDual, {.gap = 0.0, .ratio = ratio}, engine);
            expect_primal_boundary(tolerances, u);
            expect_dual_boundary(tolerances, w);
            expect_dual_boundary(tolerances, to_dual(u));
            expect_primal_boundary(tolerances, to_primal(w));
        }
    }
}

TEST(ExponentialTest, Composed)
{
    const Tolerances tolerances = biyos::test::tolerances();
    Harness primal(kPrimal);
    Harness dual(kDual);
    Engine engine(52);
    for (int draw = 0; draw < kDraws; ++draw)
    {
        const Reals w = interior_of(kDual, engine);
        const Real value = dual.barrier(w);
        EXPECT_TRUE(tolerances.compares_equal(value, primal.barrier(to_primal(w))));
    }
}

TEST(ExponentialTest, Central)
{
    const Reals central{1.290928, 0.805102, -0.827838};
    Harness harness(kPrimal);
    const Reals g = harness.gradient(central);
    const Reals h = harness.hessian(central);
    const Reals ones(central.size(), 1.0);
    for (std::size_t k = 0; k < central.size(); ++k)
    {
        const std::span<const Real> row = std::span<const Real>(h).subspan(k * 3, 3);
        const Real noise = kPrinted * (1.0 + magnitude(row, ones));
        EXPECT_TRUE(agrees(-g[k], central[k], noise)) << k;
    }
}

TEST(ExponentialTest, Steps)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Step &step : kSteps)
    {
        SCOPED_TRACE(label(step.shape) + " " + testing::PrintToString(step.du));
        Harness harness(step.shape);
        const Real length = harness.step(step.u, step.du, 1.0);
        EXPECT_EQ(std::isinf(length), std::isinf(step.length)) << length;
        EXPECT_TRUE(std::isinf(length) || tolerances.compares_equal(length / step.length, 1.0));
    }
}

TEST(ExponentialTest, Margins)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Depth &depth : kDepths)
    {
        SCOPED_TRACE(label(depth.shape) + " " + testing::PrintToString(depth.u));
        const Real margin = Harness(depth.shape).margin(depth.u);
        EXPECT_TRUE(tolerances.compares_equal(margin / depth.margin, 1.0)) << margin;
    }
}

TEST(ExponentialTest, Faces)
{
    for (const Face &face : kFaces)
    {
        SCOPED_TRACE(label(face.shape) + " " + testing::PrintToString(face.u));
        Harness harness(face.shape);
        EXPECT_EQ(harness.margin(face.u), 0.0);
        EXPECT_FALSE(harness.interior(face.u));
    }
}

TEST(ExponentialTest, Outside)
{
    for (const Shape &shape : kBoth)
    {
        Harness harness(shape);
        for (const Reals &w : kOutside)
        {
            SCOPED_TRACE(label(shape) + " " + testing::PrintToString(w));
            for (const Real value : harness.conjugate(w))
            {
                EXPECT_TRUE(std::isnan(value));
            }
            EXPECT_TRUE(std::isnan(harness.step(w, w, 1.0)));
        }
    }
}

TEST(ExponentialTest, Refused)
{
    Harness harness(kPrimal);
    for (const Reals &u : kRefused)
    {
        SCOPED_TRACE(testing::PrintToString(u));
        EXPECT_FALSE(harness.interior(u));
        EXPECT_TRUE(std::isnan(harness.step(u, negated(u), 1.0)));
    }
}

TEST(ExponentialTest, Exact)
{
    Harness harness(kPrimal);
    for (const Real plunge : kPlunges)
    {
        SCOPED_TRACE(plunge);
        const Reals w = dual_exponential_at({.scale = 1.0, .ratio = 1.0, .depth = plunge});
        const Reals u = harness.conjugate(w);
        const Reals g = harness.gradient(u);
        const Reals h = harness.hessian(u);
        for (std::size_t k = 0; k < w.size(); ++k)
        {
            const std::span<const Real> row = std::span<const Real>(h).subspan(k * 3, 3);
            EXPECT_TRUE(agrees(-g[k], w[k], rounding(3, magnitude(row, u)))) << k << ": " << g[k];
        }
    }
}

TEST(ExponentialTest, Wide)
{
    const Tolerances tolerances = biyos::test::tolerances();
    Harness primal(kPrimal);
    Harness dual(kDual);
    for (const Reals &u : kWide)
    {
        SCOPED_TRACE(testing::PrintToString(u));
        expect_returned(primal, tolerances, u);
        expect_returned(dual, tolerances, to_dual(u));
    }
}
