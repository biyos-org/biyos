#include "boxes.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/zero.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "margin.hpp"
#include "random.hpp"
#include "relax/envelopes/row.hpp"
#include "relax/envelopes/square.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

namespace
{

using biyos::Interval;
using biyos::is_zero;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::kTiniest;
using biyos::Real;
using biyos::relax::Row;
using biyos::relax::square_secant;
using biyos::test::admits;
using biyos::test::draw_box;
using biyos::test::Engine;
using biyos::test::is_free;
using biyos::test::kCap;
using biyos::test::margin_sign;
using biyos::test::points_of;

constexpr unsigned kSeed = 710;
constexpr int kBoxes = 20000;
constexpr int kHalvings = 12;
constexpr Real kFar = 1e200;

bool holds(const Row<1> &row, Real x)
{
    return !is_free(row) && admits(row, {x, x}, {x});
}

bool touches(const Row<1> &row, Real x, Real largest)
{
    return !is_free(row) && margin_sign(row, {x, x}, {x}, {4 * kEpsilon * largest, largest}) <= 0;
}

bool steep(Interval box)
{
    return std::fabs(box.lower() + box.upper()) > kCap;
}

bool is_dropped(Interval x)
{
    const Row<1> row = square_secant(x);
    return is_free(row) && is_zero(row.coefficients[0]);
}

}

TEST(EnvelopeTest, SquareCutsNoPoint)
{
    Engine engine(kSeed);
    for (int k = 0; k < kBoxes; ++k)
    {
        const Interval box = draw_box(engine);
        if (steep(box))
        {
            EXPECT_TRUE(is_dropped(box));
            continue;
        }
        const Row<1> row = square_secant(box);
        for (const Real x : points_of(box, engine))
        {
            EXPECT_TRUE(holds(row, x))
                << "w + " << row.coefficients[0] << " x <= " << row.upper << " cuts x = " << x;
        }
    }
}

TEST(EnvelopeTest, SquareTouchesEnds)
{
    Engine engine(kSeed);
    for (int k = 0; k < kBoxes; ++k)
    {
        const Interval box = draw_box(engine);
        if (steep(box))
        {
            continue;
        }
        const Row<1> row = square_secant(box);
        const Real largest = (std::max)(std::fabs(box.lower()), std::fabs(box.upper()));
        EXPECT_TRUE(touches(row, box.lower(), largest));
        EXPECT_TRUE(touches(row, box.upper(), largest));
    }
}

TEST(EnvelopeTest, SquareGapShrinks)
{
    const Real middle = -0.75;
    Real width = 2.0;
    for (int k = 0; k < kHalvings; ++k, width /= 2)
    {
        const Interval box(middle - width / 2, middle + width / 2);
        const Row<1> row = square_secant(box);
        const Real gap = row.upper - row.coefficients[0] * middle - middle * middle;
        const Real largest = std::fabs(box.lower());
        EXPECT_GE(gap, width * width / 4);
        EXPECT_LE(gap, width * width / 4 + 4 * kEpsilon * largest * largest);
    }
}

TEST(EnvelopeTest, SquareInfiniteSide)
{
    EXPECT_TRUE(is_dropped({-kInfinity, 2.0}));
    EXPECT_TRUE(is_dropped({1.0, kInfinity}));
    EXPECT_TRUE(is_dropped(Interval::entire()));
    EXPECT_TRUE(is_dropped(Interval::empty()));
    EXPECT_TRUE(is_dropped({-kFar, kFar}));
}

TEST(EnvelopeTest, SquareZeroWidth)
{
    const Row<1> row = square_secant(Interval::point(0.1));
    EXPECT_TRUE(holds(row, 0.1));
    EXPECT_TRUE(touches(row, 0.1, 0.1));
}

TEST(EnvelopeTest, SquareCap)
{
    const Real past = std::nextafter(kCap, kInfinity);
    EXPECT_TRUE(holds(square_secant({0.0, kCap}), kCap));
    EXPECT_TRUE(holds(square_secant({-kCap, 0.0}), -kCap));
    EXPECT_TRUE(is_dropped({0.0, past}));
    EXPECT_TRUE(is_dropped({-past, 0.0}));
    const Row<1> wide = square_secant({-2 * kCap, 2 * kCap});
    EXPECT_TRUE(holds(wide, 2 * kCap));
    EXPECT_TRUE(touches(wide, 2 * kCap, 2 * kCap));
}

TEST(EnvelopeTest, SquareUnderflow)
{
    const Row<1> row = square_secant({-kTiniest, 2 * kTiniest});
    EXPECT_GT(row.upper, 0.0);
    EXPECT_LE(row.upper, kTiniest);
}
