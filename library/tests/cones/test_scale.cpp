#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "harness.hpp"
#include "points.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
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
using biyos::test::negated;
using biyos::test::Reals;
using biyos::test::Shape;

constexpr std::array kFar{600, -600};
constexpr std::array kNear{300, -300};

struct Pair
{
    int primal;
    int direction;
};

constexpr std::array kPairs{
    Pair{.primal = 600, .direction = 600},
    Pair{.primal = -600, .direction = -600},
    Pair{.primal = 300, .direction = -300},
    Pair{.primal = -300, .direction = 300},
};

Reals scaled(std::span<const Real> v, int exponent)
{
    Reals out(v.size());
    for (std::size_t k = 0; k < v.size(); ++k)
    {
        out[k] = std::ldexp(v[k], exponent);
    }
    return out;
}

void expect_equal(const Tolerances &tolerances, std::span<const Real> a, std::span<const Real> b)
{
    for (std::size_t k = 0; k < a.size(); ++k)
    {
        EXPECT_TRUE(tolerances.compares_equal(a[k], b[k])) << k << ": " << a[k] << " " << b[k];
    }
}

void expect_step(Harness &harness,
                 const Tolerances &tolerances,
                 std::span<const Real> u,
                 std::span<const Real> du)
{
    const Real base = harness.step(u, du, 1.0);
    for (const Pair &pair : kPairs)
    {
        const Real alpha = harness.step(scaled(u, pair.primal), scaled(du, pair.direction), 1.0);
        const Real back = std::ldexp(alpha, pair.direction - pair.primal);
        EXPECT_TRUE(tolerances.compares_equal(back, base)) << pair.primal << ": " << back;
    }
}

}

TEST(ScaleTest, Gradient)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(31);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals u = interior_of(shape, engine);
            const Reals g = harness.gradient(u);
            for (const int exponent : kFar)
            {
                expect_equal(tolerances,
                             scaled(harness.gradient(scaled(u, exponent)), exponent),
                             g);
            }
        }
    }
}

TEST(ScaleTest, Barrier)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(32);
        const Real degree = static_cast<Real>(harness.cone().degree());
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals u = interior_of(shape, engine);
            for (const int exponent : kFar)
            {
                const Real shift = degree * exponent * std::log(2.0);
                const Real value = harness.barrier(scaled(u, exponent)) + shift;
                EXPECT_TRUE(tolerances.compares_equal(value, harness.barrier(u))) << exponent;
            }
        }
    }
}

TEST(ScaleTest, Hessian)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(33);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals u = interior_of(shape, engine);
            const Reals h = harness.hessian(u);
            const Reals inverse = harness.inverse_hessian(u);
            for (const int exponent : kNear)
            {
                const Reals v = scaled(u, exponent);
                expect_equal(tolerances, scaled(harness.hessian(v), 2 * exponent), h);
                expect_equal(tolerances,
                             scaled(harness.inverse_hessian(v), -2 * exponent),
                             inverse);
            }
        }
    }
}

TEST(ScaleTest, Conjugate)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(34);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals w = negated(harness.gradient(interior_of(shape, engine)));
            const Reals u = harness.conjugate(w);
            for (const int exponent : kFar)
            {
                expect_equal(tolerances,
                             scaled(harness.conjugate(scaled(w, exponent)), exponent),
                             u);
            }
        }
    }
}

TEST(ScaleTest, Margin)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(36);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals u = drawn(shape.dimension, engine);
            const Real margin = harness.margin(u);
            for (const int exponent : kFar)
            {
                const Real back = std::ldexp(harness.margin(scaled(u, exponent)), -exponent);
                EXPECT_TRUE(tolerances.compares_equal(back, margin)) << exponent << ": " << back;
            }
        }
    }
}

TEST(ScaleTest, Step)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(35);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals u = interior_of(shape, engine);
            expect_step(harness, tolerances, u, drawn(shape.dimension, engine));
            expect_step(harness, tolerances, u, negated(u));
        }
    }
}

TEST(ScaleTest, Infinite)
{
    Harness harness({.kind = ConeKind::SecondOrder, .dimension = 3});
    const Reals du{biyos::kInfinity, 1.0, 0.0};
    for (const int exponent : kFar)
    {
        SCOPED_TRACE(exponent);
        EXPECT_TRUE(std::isnan(harness.step(scaled(harness.axis(), exponent), du, 1.0)));
    }
}
