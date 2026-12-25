#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "harness.hpp"
#include "noise.hpp"
#include "points.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <span>

namespace
{

using biyos::ConeKind;
using biyos::Index;
using biyos::Real;
using biyos::to_size;
using biyos::Tolerances;
using biyos::test::agrees;
using biyos::test::dot;
using biyos::test::dual_of;
using biyos::test::Engine;
using biyos::test::Harness;
using biyos::test::interior_of;
using biyos::test::kDraws;
using biyos::test::kDualExponential;
using biyos::test::kExponential;
using biyos::test::kShapes;
using biyos::test::label;
using biyos::test::magnitude;
using biyos::test::moved;
using biyos::test::negated;
using biyos::test::product;
using biyos::test::Reals;
using biyos::test::rounding;
using biyos::test::Shape;
using biyos::test::unit;

constexpr Real kStep = 0x1p-17;
constexpr Index kMany = 1024;
constexpr Real kEntry = 0.643;
constexpr Real kDrift = 0.663;

Reals level(Real head, Real entry)
{
    Reals u(to_size(kMany) + 1, entry);
    u.front() = head;
    return u;
}

Real central(Real ahead, Real behind)
{
    return (ahead - behind) / (2.0 * kStep);
}

Real degree_of(const Harness &harness)
{
    return static_cast<Real>(harness.cone().degree());
}

Real noise_of(std::size_t entries, Real magnitude, Real remainder)
{
    return rounding(entries, magnitude) / kStep + kStep * kStep * remainder;
}

void expect_gradient(Harness &harness, std::span<const Real> u)
{
    const std::size_t n = u.size();
    const Reals g = harness.gradient(u);
    const Reals h = harness.hessian(u);
    const Real size = std::abs(harness.barrier(u)) + magnitude(g, u);
    for (std::size_t k = 0; k < n; ++k)
    {
        const Reals e = unit(static_cast<Index>(n), static_cast<Index>(k));
        const Real ahead = harness.barrier(moved(u, e, kStep));
        const Real behind = harness.barrier(moved(u, e, -kStep));
        const Real curvature = h[k * n + k];
        const Real noise = noise_of(n, size, curvature * std::sqrt(curvature));
        EXPECT_TRUE(agrees(g[k], central(ahead, behind), noise)) << k;
    }
}

void expect_hessian(Harness &harness, std::span<const Real> u)
{
    const std::size_t n = u.size();
    const Reals g = harness.gradient(u);
    const Reals h = harness.hessian(u);
    for (std::size_t j = 0; j < n; ++j)
    {
        const Reals e = unit(static_cast<Index>(n), static_cast<Index>(j));
        const Reals ahead = harness.gradient(moved(u, e, kStep));
        const Reals behind = harness.gradient(moved(u, e, -kStep));
        for (std::size_t i = 0; i < n; ++i)
        {
            const std::span<const Real> row = std::span<const Real>(h).subspan(i * n, n);
            const Real size = std::abs(g[i]) + magnitude(row, u);
            const Real curvature = h[j * n + j];
            const Real remainder = std::sqrt(row[i] * curvature) * curvature;
            const Real noise = noise_of(n, size, remainder);
            EXPECT_TRUE(agrees(row[j], central(ahead[i], behind[i]), noise)) << i << " " << j;
        }
    }
}

void expect_identity(const Tolerances &tolerances,
                     std::span<const Real> a,
                     std::span<const Real> b,
                     std::size_t n)
{
    for (std::size_t i = 0; i < n; ++i)
    {
        for (std::size_t j = 0; j < n; ++j)
        {
            Real entry = 0.0;
            for (std::size_t k = 0; k < n; ++k)
            {
                entry += a[i * n + k] * b[k * n + j];
            }
            EXPECT_TRUE(tolerances.compares_equal(entry, i == j ? 1.0 : 0.0)) << i << " " << j;
        }
    }
}

}

TEST(ConeTest, Gradient)
{
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(1);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            expect_gradient(harness, interior_of(shape, engine));
        }
    }
}

TEST(ConeTest, Hessian)
{
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(2);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            expect_hessian(harness, interior_of(shape, engine));
        }
    }
}

TEST(ConeTest, Homogeneity)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(3);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals u = interior_of(shape, engine);
            const Reals g = harness.gradient(u);
            EXPECT_TRUE(tolerances.compares_equal(dot(g, u), -degree_of(harness)));
            const Reals hu = product(harness.hessian(u), u);
            for (std::size_t k = 0; k < u.size(); ++k)
            {
                EXPECT_TRUE(tolerances.compares_equal(hu[k], -g[k])) << k;
            }
        }
    }
}

TEST(ConeTest, DualInterior)
{
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Harness dual(dual_of(shape));
        Engine engine(4);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            EXPECT_TRUE(dual.interior(negated(harness.gradient(interior_of(shape, engine)))));
        }
    }
}

TEST(ConeTest, Inverse)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(5);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals u = interior_of(shape, engine);
            expect_identity(tolerances, harness.inverse_hessian(u), harness.hessian(u), u.size());
        }
    }
}

TEST(ConeTest, Conjugate)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(6);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals w = interior_of(dual_of(shape), engine);
            const Reals u = harness.conjugate(w);
            EXPECT_TRUE(harness.interior(u));
            const Reals g = harness.gradient(u);
            for (std::size_t k = 0; k < w.size(); ++k)
            {
                EXPECT_TRUE(tolerances.compares_equal(-g[k], w[k])) << k;
            }
        }
    }
}

TEST(ConeTest, Bounds)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(7);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Reals u = interior_of(shape, engine);
            const Reals w = interior_of(dual_of(shape), engine);
            const Real norm = std::sqrt(dot(w, product(harness.inverse_hessian(u), w)));
            const Real inner = dot(u, w);
            EXPECT_TRUE(tolerances.compares_at_most(inner / std::sqrt(degree_of(harness)), norm));
            EXPECT_TRUE(tolerances.compares_at_most(norm, inner));
        }
    }
}

TEST(ConeTest, Scratch)
{
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        Engine engine(8);
        const Reals u = interior_of(shape, engine);
        harness.interior(u);
        harness.barrier(u);
        harness.gradient(u);
        harness.hessian(u);
        harness.inverse_hessian(u);
        harness.margin(u);
        harness.step(u, biyos::test::drawn(shape.dimension, engine), 1.0);
        harness.conjugate(u);
        EXPECT_TRUE(harness.guarded());
    }
}

TEST(ConeTest, Axis)
{
    const Tolerances tolerances = biyos::test::tolerances();
    for (const Shape &shape : kShapes)
    {
        SCOPED_TRACE(label(shape));
        Harness harness(shape);
        const Reals e = harness.axis();
        EXPECT_TRUE(harness.interior(e));
        EXPECT_TRUE(tolerances.is_zero(harness.margin(e)));
    }
}

TEST(ConeTest, AxisValues)
{
    const Tolerances tolerances = biyos::test::tolerances();
    const Real half = 1.0 / std::numbers::sqrt2;
    const Reals ones{1.0, 1.0, 1.0};
    const Reals second{1.0, 0.0, 0.0};
    const Reals rotated{half, half, 0.0};
    const Reals exponential{1.0, 1.0, -1.0};
    const Reals dual{1.0, 0.0, -1.0};
    EXPECT_EQ(Harness({.kind = ConeKind::Nonnegative, .dimension = 3}).axis(), ones);
    EXPECT_EQ(Harness({.kind = ConeKind::SecondOrder, .dimension = 3}).axis(), second);
    EXPECT_EQ(Harness(kExponential).axis(), exponential);
    EXPECT_EQ(Harness(kDualExponential).axis(), dual);
    const Reals e = Harness({.kind = ConeKind::Rotated, .dimension = 3}).axis();
    for (std::size_t k = 0; k < e.size(); ++k)
    {
        EXPECT_TRUE(tolerances.compares_equal(e[k], rotated[k])) << k;
    }
}

TEST(ConeTest, Degree)
{
    EXPECT_EQ(Harness({.kind = ConeKind::Nonnegative, .dimension = 4}).cone().degree(), 4);
    EXPECT_EQ(Harness({.kind = ConeKind::SecondOrder, .dimension = 5}).cone().degree(), 2);
    EXPECT_EQ(Harness({.kind = ConeKind::Rotated, .dimension = 6}).cone().degree(), 2);
    EXPECT_EQ(Harness(kExponential).cone().degree(), 3);
    EXPECT_EQ(Harness(kDualExponential).cone().degree(), 3);
    EXPECT_EQ(Harness({.kind = ConeKind::Nonnegative, .dimension = 4}).cone().dimension(), 4);
    EXPECT_EQ(Harness({.kind = ConeKind::Rotated, .dimension = 6}).cone().dimension(), 6);
}

TEST(ConeTest, Precision)
{
    const Tolerances tolerances = biyos::test::tolerances();
    const Real r = 1e12;
    const Real gap = 2.0 * r + 1.0;
    Harness second({.kind = ConeKind::SecondOrder, .dimension = 2});
    const Reals g = second.gradient(Reals{r + 1.0, r});
    EXPECT_TRUE(tolerances.compares_equal(g[0], -2.0 * (r + 1.0) / gap));
    EXPECT_TRUE(tolerances.compares_equal(g[1], 2.0 * r / gap));
}

TEST(ConeTest, Many)
{
    Harness harness({.kind = ConeKind::SecondOrder, .dimension = kMany + 1});
    const Real norm = 32.0 * kEntry;
    const Real along = kEntry / kDrift;
    const Real across = 1.0 / norm;
    const Reals tail = level(0.0, kEntry);
    const Reals u = level(2.0 * norm, kEntry);
    EXPECT_TRUE(agrees(harness.margin(tail), norm, rounding(1, norm)));
    EXPECT_TRUE(agrees(harness.step(harness.axis(), tail, 1.0), across, rounding(1, across)));
    EXPECT_TRUE(agrees(harness.step(u, level(0.0, kDrift), 1.0), along, rounding(1, along)));
}

TEST(ConeTest, Interior)
{
    const Real nan = std::nan("");
    const Real inf = std::numeric_limits<Real>::infinity();
    Harness nonnegative({.kind = ConeKind::Nonnegative, .dimension = 3});
    EXPECT_TRUE(nonnegative.interior(Reals{1.0, 2.0, 3.0}));
    EXPECT_FALSE(nonnegative.interior(Reals{1.0, 0.0, 3.0}));
    EXPECT_FALSE(nonnegative.interior(Reals{1.0, nan, 3.0}));
    EXPECT_FALSE(nonnegative.interior(Reals{inf, 2.0, 3.0}));
    Harness second({.kind = ConeKind::SecondOrder, .dimension = 3});
    EXPECT_TRUE(second.interior(Reals{5.0, 3.0, 3.9}));
    EXPECT_FALSE(second.interior(Reals{5.0, 3.0, 4.0}));
    EXPECT_FALSE(second.interior(Reals{-1.0, 0.0, 0.0}));
    EXPECT_FALSE(second.interior(Reals{nan, 0.0, 0.0}));
    EXPECT_FALSE(second.interior(Reals{inf, 0.0, 0.0}));
    Harness rotated({.kind = ConeKind::Rotated, .dimension = 3});
    EXPECT_TRUE(rotated.interior(Reals{1.0, 0.5, 0.99}));
    EXPECT_FALSE(rotated.interior(Reals{1.0, 0.5, 1.01}));
    EXPECT_FALSE(rotated.interior(Reals{-1.0, -1.0, 0.0}));
    EXPECT_FALSE(rotated.interior(Reals{1.0, nan, 0.0}));
    EXPECT_FALSE(rotated.interior(Reals{inf, 1.0, 0.0}));
    EXPECT_FALSE(rotated.interior(Reals{inf, inf, 0.0}));
    Harness exponential(kExponential);
    EXPECT_TRUE(exponential.interior(Reals{2.72, 1.0, 1.0}));
    EXPECT_FALSE(exponential.interior(Reals{2.71, 1.0, 1.0}));
    EXPECT_FALSE(exponential.interior(Reals{1.0, 1.0, 0.0}));
    EXPECT_FALSE(exponential.interior(Reals{1.0, 0.0, -1.0}));
    EXPECT_FALSE(exponential.interior(Reals{-1.0, -1.0, -1.0}));
    EXPECT_FALSE(exponential.interior(Reals{nan, 1.0, -1.0}));
    EXPECT_FALSE(exponential.interior(Reals{inf, 1.0, -1.0}));
    EXPECT_FALSE(exponential.interior(Reals{1.0, 1.0, -inf}));
    EXPECT_FALSE(exponential.interior(Reals{1e10, 1e10, -1e-300}));
    Harness dual(kDualExponential);
    EXPECT_TRUE(dual.interior(Reals{0.37, 0.0, -1.0}));
    EXPECT_FALSE(dual.interior(Reals{0.36, 0.0, -1.0}));
    EXPECT_FALSE(dual.interior(Reals{1.0, 1.0, 0.0}));
    EXPECT_FALSE(dual.interior(Reals{-1.0, 1.0, 1.0}));
    EXPECT_FALSE(dual.interior(Reals{1.0, nan, -1.0}));
    EXPECT_FALSE(dual.interior(Reals{1.0, inf, -1.0}));
}
