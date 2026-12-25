#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "harness.hpp"
#include "near.hpp"
#include "noise.hpp"
#include "points.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

namespace
{

using biyos::ConeKind;
using biyos::Index;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::kLargest;
using biyos::kTiniest;
using biyos::Real;
using biyos::Tolerances;
using biyos::test::agrees;
using biyos::test::dot;
using biyos::test::drawn;
using biyos::test::Edge;
using biyos::test::Engine;
using biyos::test::Harness;
using biyos::test::interior_of;
using biyos::test::kDraws;
using biyos::test::kDualExponential;
using biyos::test::kExponential;
using biyos::test::kGaps;
using biyos::test::kRatios;
using biyos::test::kShapes;
using biyos::test::label;
using biyos::test::magnitude;
using biyos::test::moved;
using biyos::test::near_point;
using biyos::test::negated;
using biyos::test::Reals;
using biyos::test::rounding;
using biyos::test::Shape;

using std::numbers::sqrt2;

constexpr Real kInside = 0.99;
constexpr Real kOutside = 1.01;
constexpr Real kThird = 1.0 / 3.0;
constexpr Real kNear = 1e-12;
constexpr Real kSlight = 3e-9;

constexpr std::array kBarriers{1e-6, 1e-7, 1e-8, 1e-9, 1e-10};

constexpr std::array kRound{
    Shape{.kind = ConeKind::SecondOrder, .dimension = 2},
    Shape{.kind = ConeKind::SecondOrder, .dimension = 5},
    Shape{.kind = ConeKind::Rotated, .dimension = 3},
    Shape{.kind = ConeKind::Rotated, .dimension = 6},
    kExponential,
    kDualExponential,
};

constexpr std::array kPromised{
    Shape{.kind = ConeKind::Nonnegative, .dimension = 2},
    Shape{.kind = ConeKind::Nonnegative, .dimension = 3},
    Shape{.kind = ConeKind::Nonnegative, .dimension = 10},
    Shape{.kind = ConeKind::SecondOrder, .dimension = 2},
    Shape{.kind = ConeKind::SecondOrder, .dimension = 3},
    Shape{.kind = ConeKind::SecondOrder, .dimension = 10},
    Shape{.kind = ConeKind::Rotated, .dimension = 2},
    Shape{.kind = ConeKind::Rotated, .dimension = 3},
    Shape{.kind = ConeKind::Rotated, .dimension = 10},
    kExponential,
    kDualExponential,
};

struct Stretch
{
    ConeKind kind;
    Reals u;
    Reals du;
    Real length;
};

struct Point
{
    ConeKind kind;
    Reals u;
};

constexpr std::array kFractions{0.0, kInside, 1.0};

const std::vector<Point> kStrays{
    {.kind = ConeKind::Nonnegative, .u = {1.0, -1.0}},
    {.kind = ConeKind::SecondOrder, .u = {1.0, 1.0, 0.0}},
    {.kind = ConeKind::SecondOrder, .u = {1.0, 2.0, 0.0}},
    {.kind = ConeKind::Rotated, .u = {1.0, 1.0, 2.0}},
    {.kind = ConeKind::Rotated, .u = {kLargest, kLargest, kLargest}},
    {.kind = ConeKind::Exponential, .u = {1.0, 1.0, 1.0}},
    {.kind = ConeKind::DualExponential, .u = {1.0, 1.0, 1.0}},
};

const std::vector<Stretch> kStretches{
    {.kind = ConeKind::Rotated, .u = {1e-10, 1e-10}, .du = {1.0, -1e-310}, .length = 1e300},
    {.kind = ConeKind::Rotated, .u = {1.0, 1e-28, 0.0}, .du = {1e300, -1e-24, 0.0}, .length = 1e-4},
    {.kind = ConeKind::Rotated,
     .u = {1.0, 1e-28, 1e-20},
     .du = {1e300, -1e-24, 0.0},
     .length = 1e-4},
    {.kind = ConeKind::Rotated,
     .u = {1.0, 1e-28, 0.0},
     .du = {1e300, -1e-24, 1e140},
     .length = 1.9996000799840029e-8},
    {.kind = ConeKind::SecondOrder,
     .u = {1.0, 1.0 - 0x1p-30, 0.0},
     .du = {1.0, 1.0 + 0x1p-30, 0.0},
     .length = 1.0},
    {.kind = ConeKind::SecondOrder,
     .u = {kLargest, 0.0, 0.0},
     .du = {kLargest, kLargest, kLargest},
     .length = 1.0 + sqrt2},
};

Reals quadratic_normal(ConeKind kind, std::span<const Real> p)
{
    Reals normal = negated(p);
    normal[0] = p[0];
    if (kind == ConeKind::Rotated)
    {
        normal[0] = p[1];
        normal[1] = p[0];
    }
    return normal;
}

Real power_at(Real above, Real below)
{
    return std::log((std::max)(kTiniest, above)) - std::log((std::max)(kTiniest, below));
}

Reals exponential_normal(std::span<const Real> p)
{
    const Real power = power_at(p[0], p[1]);
    const Real scale = std::exp((std::min)(0.0, power));
    return {std::exp((std::min)(0.0, -power)), (power - 1.0) * scale, -scale};
}

Reals dual_normal(std::span<const Real> p)
{
    const Real power = power_at(p[0], -p[2]);
    const Real scale = std::exp((std::min)(0.0, power));
    return {std::exp((std::min)(0.0, -power)), scale, -power * scale};
}

Reals normal_of(ConeKind kind, std::span<const Real> p)
{
    switch (kind)
    {
    case ConeKind::Nonnegative:
    case ConeKind::SecondOrder:
    case ConeKind::Rotated:
        return quadratic_normal(kind, p);
    case ConeKind::Exponential:
        return exponential_normal(p);
    case ConeKind::DualExponential:
        return dual_normal(p);
    case ConeKind::Power:
    case ConeKind::DualPower:
    case ConeKind::Semidefinite:
        break;
    }
    return {};
}

Real noise_at(ConeKind kind, std::span<const Real> u, std::span<const Real> p)
{
    const Reals normal = normal_of(kind, p);
    const Real moment = magnitude(normal, u) + magnitude(normal, moved(p, u, -1.0));
    return rounding(u.size(), moment / dot(normal, u));
}

void expect_chord(Harness &harness, const Shape &shape, const Edge &edge, Engine &engine)
{
    const Reals u = near_point(shape, edge, engine);
    const Reals p = near_point(shape, {.gap = 0.0, .ratio = 1.0}, engine);
    const Real alpha = harness.step(u, moved(p, u, -1.0), 1.0);
    EXPECT_TRUE(agrees(alpha, 1.0, noise_at(shape.kind, u, p))) << edge.gap << " " << edge.ratio;
}

void expect_promise(Harness &harness, const Shape &shape, Real mu, Engine &engine)
{
    const Reals u = near_point(shape, {.gap = mu, .ratio = 1.0}, engine);
    const Reals du = drawn(shape.dimension, engine);
    const Real alpha = harness.step(u, du, 1.0 - mu);
    if (std::isfinite(alpha))
    {
        EXPECT_TRUE(harness.interior(moved(u, du, alpha))) << mu;
    }
}

void expect_kept(Harness &harness, const Shape &shape, Real mu, Engine &engine)
{
    const Reals u = near_point(shape, {.gap = mu, .ratio = 1.0}, engine);
    const Reals du = drawn(shape.dimension, engine);
    const Real far = harness.step(u, du, 1.0);
    if (std::isfinite(far))
    {
        const Real noise = noise_at(shape.kind, u, moved(u, du, far));
        EXPECT_GE(harness.step(u, du, 1.0 - mu), (1.0 - 2.0 * (mu + noise)) * far) << mu;
    }
}

void expect_refused(Harness &harness, std::span<const Real> u)
{
    const Reals e = harness.axis();
    EXPECT_FALSE(harness.interior(u)) << testing::PrintToString(u);
    for (const Reals &du : {e, negated(e), Reals(e.size(), 0.0)})
    {
        for (const Real fraction : kFractions)
        {
            const Real alpha = harness.step(u, du, fraction);
            EXPECT_TRUE(std::isnan(alpha)) << testing::PrintToString(u) << " " << alpha;
        }
    }
}

void expect_boundary(Harness &harness,
                     const Tolerances &tolerances,
                     std::span<const Real> u,
                     std::span<const Real> du)
{
    const Real alpha = harness.step(u, du, 1.0);
    if (std::isinf(alpha))
    {
        EXPECT_TRUE(tolerances.is_zero(harness.margin(du)));
        return;
    }
    EXPECT_TRUE(tolerances.is_zero(harness.margin(moved(u, du, alpha))));
    EXPECT_TRUE(harness.interior(moved(u, du, kInside * alpha)));
    EXPECT_FALSE(harness.interior(moved(u, du, kOutside * alpha)));
    EXPECT_TRUE(tolerances.compares_equal(harness.step(u, du, kInside), kInside * alpha));
}

}

TEST(StepTest, Boundary)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(11);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals u = interior_of(shape, engine);
            expect_boundary(harness, tolerances, u, drawn(shape.dimension, engine));
        }
    }
}

TEST(StepTest, Inward)
{
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(12);
        const Reals u = interior_of(shape, engine);
        EXPECT_TRUE(std::isinf(harness.step(u, harness.axis(), 1.0)));
        EXPECT_TRUE(std::isinf(harness.step(u, interior_of(shape, engine), 1.0)));
        EXPECT_TRUE(std::isinf(harness.step(u, Reals(u.size(), 0.0), 1.0)));
    }
}

TEST(StepTest, Origin)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(13);
        const Reals e = harness.axis();
        EXPECT_TRUE(tolerances.compares_equal(harness.step(e, negated(e), 1.0), 1.0));
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals u = interior_of(shape, engine);
            EXPECT_TRUE(tolerances.compares_equal(harness.step(u, negated(u), 1.0), 1.0));
            EXPECT_TRUE(tolerances.compares_equal(harness.step(u, moved(u, u, -3.0), 1.0), 0.5));
            EXPECT_TRUE(tolerances.compares_equal(harness.step(u, moved(u, u, -4.0), 1.0), kThird));
        }
    }
}

TEST(StepTest, Apex)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(15);
        const Reals e = harness.axis();
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals u = interior_of(shape, engine);
            const Reals edge = moved(u, e, -harness.step(u, negated(e), 1.0));
            const Reals near = moved(edge, e, kNear);
            ASSERT_TRUE(harness.interior(near));
            EXPECT_TRUE(tolerances.compares_equal(harness.step(near, negated(near), 1.0), 1.0));
        }
    }
}

TEST(StepTest, Lateral)
{
    const Tolerances tolerances = biyos::test::tolerances();
    Harness harness({.kind = ConeKind::SecondOrder, .dimension = 3});
    const Reals e = harness.axis();
    for (const Real head : {0.5, -0.5, -kSlight})
    {
        SCOPED_TRACE(head);
        const Real expected = 1.0 / (1.0 - head);
        EXPECT_TRUE(tolerances.is_zero(harness.step(e, Reals{head, 1.0, 0.0}, 1.0) - expected));
    }
}

TEST(StepTest, Opposite)
{
    Harness harness({.kind = ConeKind::SecondOrder, .dimension = 3});
    for (const Real gap : kGaps)
    {
        SCOPED_TRACE(gap);
        const Real expected = 5.0 + gap / 2.0;
        const Real alpha = harness.step(Reals{5.0 + gap, 3.0, 4.0}, Reals{-1.0, -0.6, -0.8}, 1.0);
        EXPECT_TRUE(agrees(alpha, expected, rounding(3, expected)));
    }
}

TEST(StepTest, Chord)
{
    for (const Shape &shape : kRound)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(19);
        for (const Real gap : kGaps)
        {
            for (const Real ratio : kRatios)
            {
                for (int draw = 0; draw < kDraws; ++draw)
                {
                    expect_chord(harness, shape, {.gap = gap, .ratio = ratio}, engine);
                }
            }
        }
    }
}

TEST(StepTest, Promise)
{
    for (const Shape &shape : kPromised)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(20);
        for (const Real mu : kBarriers)
        {
            for (int draw = 0; draw < kDraws; ++draw)
            {
                expect_promise(harness, shape, mu, engine);
            }
        }
    }
}

TEST(StepTest, Kept)
{
    for (const Shape &shape : kRound)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(21);
        for (const Real mu : kBarriers)
        {
            for (int draw = 0; draw < kDraws; ++draw)
            {
                expect_kept(harness, shape, mu, engine);
            }
        }
    }
}

TEST(StepTest, Largest)
{
    const Shape shape{.kind = ConeKind::Nonnegative, .dimension = 1};
    Harness harness(shape);
    Engine engine(22);
    for (int draw = 0; draw < 10 * kDraws; ++draw)
    {
        const Reals u = interior_of(shape, engine);
        const Reals du = negated(interior_of(shape, engine));
        const Real far = harness.step(u, du, 1.0);
        const Real alpha = harness.step(u, du, 1.0 - kEpsilon / 2.0);
        EXPECT_TRUE(harness.interior(moved(u, du, alpha)));
        EXPECT_GE(alpha, (1.0 - 4.0 * kEpsilon) * far);
    }
}

TEST(StepTest, Doubled)
{
    Harness harness({.kind = ConeKind::SecondOrder, .dimension = 2});
    const Reals u{1.0, 1.0 - kEpsilon / 2.0};
    const Reals du{0.0, 1.0};
    const Real far = harness.step(u, du, 1.0);
    const Real alpha = harness.step(u, du, 0.9);
    EXPECT_TRUE(agrees(far, kEpsilon / 2.0, rounding(2, far)));
    EXPECT_TRUE(agrees(alpha, 0.2 * far, rounding(2, far)));
    EXPECT_TRUE(harness.interior(moved(u, du, alpha)));
}

TEST(StepTest, Huge)
{
    Harness harness({.kind = ConeKind::SecondOrder, .dimension = 2});
    const Reals u{1.2e308, 0.5e308};
    const Reals du{1.0e308, 1.5e308};
    EXPECT_TRUE(harness.interior(u));
    EXPECT_TRUE(agrees(harness.step(u, du, 1.0), 1.4, rounding(2, 1.4)));
    EXPECT_EQ(harness.step(u, du, 0.3), 0.0);
}

TEST(StepTest, Stretch)
{
    for (const Stretch &stretch : kStretches)
    {
        SCOPED_TRACE(testing::PrintToString(stretch.du));
        const std::size_t n = stretch.u.size();
        Harness harness({.kind = stretch.kind, .dimension = static_cast<Index>(n)});
        const Real length = harness.step(stretch.u, stretch.du, 1.0);
        EXPECT_TRUE(agrees(length, stretch.length, rounding(n, stretch.length))) << length;
    }
}

TEST(StepTest, Rest)
{
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        const Reals e = harness.axis();
        EXPECT_EQ(harness.step(e, e, 0.0), 0.0);
        EXPECT_EQ(harness.step(e, negated(e), 0.0), 0.0);
    }
}

TEST(StepTest, Refused)
{
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        const Reals e = harness.axis();
        for (const Real odd : {-1.0, 0.0, kInfinity, std::nan("")})
        {
            Reals u = e;
            u.front() = odd;
            expect_refused(harness, u);
        }
        expect_refused(harness, negated(e));
        expect_refused(harness, Reals(e.size(), 0.0));
    }
}

TEST(StepTest, Outside)
{
    for (const Point &point : kStrays)
    {
        Harness harness({.kind = point.kind, .dimension = static_cast<Index>(point.u.size())});
        expect_refused(harness, point.u);
    }
}

TEST(StepTest, Nan)
{
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(14);
        const Reals u = interior_of(shape, engine);
        Reals du = drawn(shape.dimension, engine);
        du.back() = std::nan("");
        EXPECT_TRUE(std::isnan(harness.step(u, du, 1.0)));
        EXPECT_TRUE(std::isnan(harness.step(u, du, kInside)));
    }
}
