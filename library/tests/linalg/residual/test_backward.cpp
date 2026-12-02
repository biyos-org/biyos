#include "linalg/residual/backward.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <vector>

namespace
{

using biyos::identical;
using biyos::Real;
using biyos::linalg::Backward;
using biyos::linalg::backward_of;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kEpsilon = std::numeric_limits<Real>::epsilon();

struct Row
{
    Real residual;
    Real magnitude;
    Real b;
    Real norm;
};

Backward measured(const std::vector<Row> &rows, Real x_norm)
{
    std::vector<Real> residual;
    std::vector<Real> magnitude;
    std::vector<Real> b;
    std::vector<Real> norms;
    for (const Row &row : rows)
    {
        residual.push_back(row.residual);
        magnitude.push_back(row.magnitude);
        b.push_back(row.b);
        norms.push_back(row.norm);
    }
    return backward_of({
        .residual = residual,
        .magnitude = magnitude,
        .b = b,
        .norms = norms,
        .x_norm = x_norm,
    });
}

Real cutoff(Real rows)
{
    return 1000.0 * rows * kEpsilon;
}

}

TEST(BackwardTest, Zero)
{
    const Backward backward = measured({{0.0, 0.0, 0.0, 0.0}, {0.0, 0.0, 0.0, 0.0}}, 0.0);
    EXPECT_TRUE(identical(backward.omega1, 0.0));
    EXPECT_TRUE(identical(backward.omega2, 0.0));
    EXPECT_TRUE(identical(backward.worst(), 0.0));
}

TEST(BackwardTest, FirstClass)
{
    const Backward backward = measured({{1.0, 3.0, 1.0, 1.0}, {-2.0, 1.0, -3.0, 1.0}}, 1.0);
    EXPECT_TRUE(identical(backward.omega1, 0.5));
    EXPECT_TRUE(identical(backward.omega2, 0.0));
}

TEST(BackwardTest, SecondClass)
{
    const Backward backward = measured({{0x1p-60, 0.0, 0.0, 2.0}, {1.0, 3.0, 1.0, 1.0}}, 4.0);
    EXPECT_TRUE(identical(backward.omega1, 0.25));
    EXPECT_TRUE(identical(backward.omega2, 0x1p-63));
}

TEST(BackwardTest, SecondMagnitude)
{
    const Real small = 0x1p-43;
    const Backward backward = measured({{1.0, small, 0.0, 1.0}}, 1.0);
    EXPECT_TRUE(identical(backward.omega1, 0.0));
    EXPECT_TRUE(identical(backward.omega2, 1.0 / (1.0 + small)));
}

TEST(BackwardTest, Worst)
{
    EXPECT_TRUE(identical((Backward{.omega1 = 0.25, .omega2 = 0.5}).worst(), 0.5));
    EXPECT_TRUE(identical((Backward{.omega1 = 0.5, .omega2 = 0.25}).worst(), 0.5));
}

TEST(BackwardTest, Cutoff)
{
    const Real at = cutoff(2.0);
    const Real above = std::nextafter(at, kInfinity);
    const Backward on = measured({{at, at, 0.0, 1.0}, {0.0, 0.0, 0.0, 0.0}}, 1.0);
    EXPECT_TRUE(identical(on.omega1, 0.0));
    EXPECT_TRUE(identical(on.omega2, at / (at + 1.0)));
    const Backward off = measured({{above, above, 0.0, 1.0}, {0.0, 0.0, 0.0, 0.0}}, 1.0);
    EXPECT_TRUE(identical(off.omega1, 1.0));
    EXPECT_TRUE(identical(off.omega2, 0.0));
}

TEST(BackwardTest, CutoffSide)
{
    const Real b = cutoff(1.0) * (1.0 + 0x1p-50);
    const Backward backward = measured({{b, 0.0, b, 1.0}}, 1.0);
    EXPECT_TRUE(identical(backward.omega1, 0.0));
    EXPECT_TRUE(identical(backward.omega2, b));
}

TEST(BackwardTest, EmptyRow)
{
    const Backward backward = measured({{0x1p-70, 0.0, 0.0, 0.0}}, 1.0);
    EXPECT_TRUE(identical(backward.omega1, 0.0));
    EXPECT_TRUE(identical(backward.omega2, kInfinity));
}

TEST(BackwardTest, Overflow)
{
    const Backward spread = measured({{1e300, 1e300, 2e300, 1e300}}, 1e10);
    EXPECT_TRUE(identical(spread.worst(), kInfinity));
    const Backward magnitude = measured({{1.0, 1e308, 1e308, 1.0}}, 1.0);
    EXPECT_TRUE(identical(magnitude.omega1, kInfinity));
    const Backward exact = measured({{0.0, 1e308, 1e308, 1e300}}, 1e10);
    EXPECT_TRUE(identical(exact.worst(), 0.0));
}

TEST(BackwardTest, NotFinite)
{
    for (const Real bad : {kInfinity, -kInfinity, kNan})
    {
        const Backward residual = measured({{1.0, 1.0, 1.0, 1.0}, {bad, 1.0, 1.0, 1.0}}, 1.0);
        EXPECT_TRUE(identical(residual.omega1, kInfinity));
        EXPECT_TRUE(identical(residual.omega2, kInfinity));
        const Backward magnitude = measured({{1.0, 1.0, 1.0, 1.0}, {1.0, bad, 1.0, 1.0}}, 1.0);
        EXPECT_TRUE(identical(magnitude.worst(), kInfinity));
        const Backward norm = measured({{1.0, 1.0, 1.0, 1.0}}, bad);
        EXPECT_TRUE(identical(norm.worst(), kInfinity));
    }
}
