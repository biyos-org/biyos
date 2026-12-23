#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "harness.hpp"
#include "near.hpp"
#include "noise.hpp"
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
using biyos::test::agrees;
using biyos::test::dot;
using biyos::test::Edge;
using biyos::test::Engine;
using biyos::test::Harness;
using biyos::test::kDraws;
using biyos::test::kGaps;
using biyos::test::kRatios;
using biyos::test::kShapes;
using biyos::test::label;
using biyos::test::near_point;
using biyos::test::negated;
using biyos::test::product;
using biyos::test::Reals;
using biyos::test::rounding;
using biyos::test::Shape;

constexpr std::array kDepths{0, 10, 20, 30, 40};
constexpr std::array kTilts{0, 13, -13, 900, -900};

using Check = void (*)(Harness &harness, std::span<const Real> u, Real noise);

void draw_near(Harness &harness, const Shape &shape, const Edge &edge, Check check)
{
    SCOPED_TRACE(testing::Message()
                 << label(shape) << " gap " << edge.gap << " ratio " << edge.ratio);
    Engine engine(41);
    for (int draw = 0; draw < kDraws; ++draw)
    {
        const Reals u = near_point(shape, edge, engine);
        check(harness, u, rounding(u.size(), 1.0 / edge.gap));
    }
}

void sweep(Check check)
{
    for (const Shape &shape : kShapes)
    {
        Harness harness(shape);
        for (const Real gap : kGaps)
        {
            for (const Real ratio : kRatios)
            {
                draw_near(harness, shape, {.gap = gap, .ratio = ratio}, check);
            }
        }
    }
}

void expect_close(std::span<const Real> values, std::span<const Real> expected, Real noise)
{
    for (std::size_t k = 0; k < values.size(); ++k)
    {
        EXPECT_TRUE(agrees(values[k], expected[k], noise * std::abs(expected[k])))
            << k << ": " << values[k] << " " << expected[k];
    }
}

void expect_interior(Harness &harness, std::span<const Real> u, Real)
{
    EXPECT_TRUE(harness.interior(u));
}

void expect_gradient(Harness &harness, std::span<const Real> u, Real noise)
{
    const Real degree = static_cast<Real>(harness.cone().degree());
    EXPECT_TRUE(agrees(dot(harness.gradient(u), u), -degree, noise * degree));
}

void expect_hessian(Harness &harness, std::span<const Real> u, Real noise)
{
    expect_close(product(harness.hessian(u), u), negated(harness.gradient(u)), noise);
}

void expect_inverse(Harness &harness, std::span<const Real> u, Real noise)
{
    expect_close(product(harness.inverse_hessian(u), harness.gradient(u)), negated(u), noise);
}

void expect_conjugate(Harness &harness, std::span<const Real> u, Real noise)
{
    expect_close(harness.conjugate(negated(harness.gradient(u))), u, noise);
}

void expect_origin(Harness &harness, std::span<const Real> u, Real noise)
{
    EXPECT_TRUE(agrees(harness.step(u, negated(u), 1.0), 1.0, noise));
}

Reals tilted(int tilt, int depth)
{
    const Real lift = 1.0 + std::ldexp(1.0, -depth);
    return {std::ldexp(1.0, tilt), std::ldexp(12.5 * lift, -tilt), 3.0, 4.0};
}

}

TEST(NearTest, Interior)
{
    sweep(expect_interior);
}

TEST(NearTest, Gradient)
{
    sweep(expect_gradient);
}

TEST(NearTest, Hessian)
{
    sweep(expect_hessian);
}

TEST(NearTest, Inverse)
{
    sweep(expect_inverse);
}

TEST(NearTest, Conjugate)
{
    sweep(expect_conjugate);
}

TEST(NearTest, Origin)
{
    sweep(expect_origin);
}

TEST(NearTest, Tilt)
{
    Harness harness({.kind = ConeKind::Rotated, .dimension = 4});
    for (const int tilt : kTilts)
    {
        for (const int depth : kDepths)
        {
            SCOPED_TRACE(testing::Message() << "tilt " << tilt << " depth " << depth);
            const Reals u = tilted(tilt, depth);
            const Real expected = depth * std::log(2.0) - std::log(25.0);
            const Real noise = rounding(u.size(), std::ldexp(1.0, depth));
            EXPECT_TRUE(harness.interior(u));
            EXPECT_TRUE(agrees(harness.barrier(u), expected, noise));
        }
    }
}
