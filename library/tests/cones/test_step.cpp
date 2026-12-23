#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "harness.hpp"
#include "points.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <span>

namespace
{

using biyos::ConeKind;
using biyos::kEpsilon;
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
using biyos::test::negated;
using biyos::test::Reals;
using biyos::test::Shape;

constexpr Real kInside = 0.99;
constexpr Real kOutside = 1.01;
constexpr Real kThird = 1.0 / 3.0;
constexpr Real kNear = 1e-12;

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
