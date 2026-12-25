#include "boxes.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/zero.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "margin.hpp"
#include "random.hpp"
#include "relax/envelopes/product.hpp"
#include "relax/envelopes/row.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace
{

using biyos::Interval;
using biyos::is_point;
using biyos::is_zero;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::kTiniest;
using biyos::Real;
using biyos::relax::product_envelope;
using biyos::relax::ProductEnvelope;
using biyos::relax::Row;
using biyos::test::admits;
using biyos::test::draw_box;
using biyos::test::Engine;
using biyos::test::is_free;
using biyos::test::kCap;
using biyos::test::margin_sign;
using biyos::test::points_of;

constexpr unsigned kSeed = 709;
constexpr int kBoxes = 2000;
constexpr int kHalvings = 12;
constexpr Real kFar = 1e6;
constexpr Real kHuge = 1e9;

using Presence = std::array<bool, 4>;

constexpr Presence kAll{true, true, true, true};
constexpr Presence kPinned{true, false, true, false};

struct Point
{
    Real x;
    Real y;
};

struct Case
{
    Interval x;
    Interval y;
    Presence rows;
};

std::array<Row<2>, 4> rows_of(const ProductEnvelope &envelope)
{
    return {envelope.below[0], envelope.below[1], envelope.above[0], envelope.above[1]};
}

Presence presence(const ProductEnvelope &envelope)
{
    Presence present{};
    std::ranges::transform(rows_of(envelope),
                           present.begin(),
                           [](const Row<2> &row) { return !is_free(row); });
    return present;
}

Presence expected(Interval x, Interval y)
{
    return is_point(x) || is_point(y) ? kPinned : kAll;
}

bool holds(const Row<2> &row, Point at)
{
    return admits(row, {at.x, at.y}, {at.x, at.y});
}

bool touches(const Row<2> &row, Point at, Point corner)
{
    const Real scale = 2 * kEpsilon * std::fabs(corner.x);
    return !is_free(row) &&
           margin_sign(row, {at.x, at.y}, {at.x, at.y}, {scale, std::fabs(corner.y)}) <= 0;
}

void expect_holds(const ProductEnvelope &envelope, Point at)
{
    for (const Row<2> &row : rows_of(envelope))
    {
        EXPECT_TRUE(holds(row, at)) << "row " << row.lower << " <= w + " << row.coefficients[0]
                                    << " x + " << row.coefficients[1] << " y <= " << row.upper
                                    << " cuts x = " << at.x << ", y = " << at.y;
    }
}

void expect_touches(const Row<2> &row, const std::array<Point, 3> &corners)
{
    for (const Point corner : corners)
    {
        EXPECT_TRUE(touches(row, corner, corners.front()))
            << "x = " << corner.x << ", y = " << corner.y;
    }
}

void expect_pinned(const ProductEnvelope &envelope, Point tangent, Point at)
{
    for (const Row<2> &row : {envelope.below[0], envelope.above[0]})
    {
        EXPECT_EQ(row.coefficients, (std::array{-tangent.y, -tangent.x}));
        EXPECT_TRUE(holds(row, at) && touches(row, at, tangent))
            << "x = " << at.x << ", y = " << at.y;
    }
}

Real height_at(const Row<2> &row, Real side, Point at)
{
    return side - row.coefficients[0] * at.x - row.coefficients[1] * at.y;
}

Real gap_at(const ProductEnvelope &envelope, Point at)
{
    const auto &[below, above] = envelope;
    const Real lower = (std::max)(height_at(below[0], below[0].lower, at),
                                  height_at(below[1], below[1].lower, at));
    const Real upper = (std::min)(height_at(above[0], above[0].upper, at),
                                  height_at(above[1], above[1].upper, at));
    return upper - lower;
}

void expect_cases(const std::vector<Case> &cases)
{
    for (const Case &item : cases)
    {
        EXPECT_EQ(presence(product_envelope(item.x, item.y)), item.rows)
            << "x in [" << item.x.lower() << ", " << item.x.upper() << "], y in [" << item.y.lower()
            << ", " << item.y.upper() << "]";
    }
}

}

TEST(EnvelopeTest, ProductCutsNoPoint)
{
    Engine engine(kSeed);
    for (int k = 0; k < kBoxes; ++k)
    {
        const Interval x = draw_box(engine);
        const Interval y = draw_box(engine);
        const ProductEnvelope envelope = product_envelope(x, y);
        ASSERT_EQ(presence(envelope), expected(x, y));
        for (const Real first : points_of(x, engine))
        {
            for (const Real second : points_of(y, engine))
            {
                expect_holds(envelope, {first, second});
            }
        }
    }
}

TEST(EnvelopeTest, ProductTouchesCorners)
{
    Engine engine(kSeed);
    for (int k = 0; k < kBoxes; ++k)
    {
        const Interval x = draw_box(engine);
        const Interval y = draw_box(engine);
        if (is_point(x) || is_point(y))
        {
            continue;
        }
        const auto [below, above] = product_envelope(x, y);
        const Point low{x.lower(), y.lower()};
        const Point high{x.upper(), y.upper()};
        const Point right{x.upper(), y.lower()};
        const Point left{x.lower(), y.upper()};
        expect_touches(below[0], {low, right, left});
        expect_touches(below[1], {high, right, left});
        expect_touches(above[0], {right, low, high});
        expect_touches(above[1], {left, low, high});
    }
}

TEST(EnvelopeTest, ProductGapShrinks)
{
    const Point middle{1.5, -0.25};
    Real width = 2.0;
    for (int k = 0; k < kHalvings; ++k, width /= 2)
    {
        const Interval x(middle.x - width / 2, middle.x + width / 2);
        const Interval y(middle.y - width / 2, middle.y + width / 2);
        const Real gap = gap_at(product_envelope(x, y), middle);
        const Real largest = x.upper() * std::fabs(y.lower());
        EXPECT_GE(gap, width * width / 2);
        EXPECT_LE(gap, width * width / 2 + 4 * kEpsilon * largest);
    }
}

TEST(EnvelopeTest, ProductInfiniteSide)
{
    const Interval finite(-1.0, 3.0);
    const Interval down(-kInfinity, 2.0);
    const Interval up(1.0, kInfinity);
    expect_cases({
        {.x = down, .y = finite, .rows = {false, true, true, false}},
        {.x = up, .y = finite, .rows = {true, false, false, true}},
        {.x = finite, .y = down, .rows = {false, true, false, true}},
        {.x = finite, .y = up, .rows = {true, false, true, false}},
        {.x = up, .y = up, .rows = {true, false, false, false}},
        {.x = down, .y = down, .rows = {false, true, false, false}},
        {.x = down, .y = up, .rows = {false, false, true, false}},
        {.x = up, .y = down, .rows = {false, false, false, true}},
        {.x = Interval::entire(), .y = finite, .rows = {}},
        {.x = finite, .y = Interval::empty(), .rows = {}},
    });
    const ProductEnvelope envelope = product_envelope(down, finite);
    for (const Real x : {-kFar, -1.0, 0.1, 2.0})
    {
        for (const Real y : {-1.0, 0.1, 3.0})
        {
            expect_holds(envelope, {x, y});
        }
    }
}

TEST(EnvelopeTest, ProductFreeRow)
{
    for (const Row<2> &row : rows_of(product_envelope(Interval::entire(), Interval::entire())))
    {
        EXPECT_TRUE(is_free(row));
        EXPECT_TRUE(is_zero(row.coefficients[0]) && is_zero(row.coefficients[1]));
    }
}

TEST(EnvelopeTest, ProductPinnedFactor)
{
    struct Other
    {
        Interval box;
        Real tangent;
    };
    const std::vector<Other> others{
        {.box = Interval::entire(), .tangent = 0.0},
        {.box = {-kHuge, kHuge}, .tangent = 0.0},
        {.box = {-kInfinity, 2.0}, .tangent = 2.0},
        {.box = {1.0, kInfinity}, .tangent = 1.0},
        {.box = {-1.0 / 3, 7.0}, .tangent = 7.0},
        {.box = {-7.0, 0.0}, .tangent = -7.0},
        {.box = Interval::point(0.1), .tangent = 0.1},
    };
    for (const Real value : {0.1, -3.0, 0.0, kCap, -kCap})
    {
        const Interval pinned = Interval::point(value);
        for (const auto &[box, tangent] : others)
        {
            const ProductEnvelope left = product_envelope(pinned, box);
            const ProductEnvelope right = product_envelope(box, pinned);
            EXPECT_EQ(presence(left), kPinned) << value << " times " << box.lower();
            EXPECT_EQ(presence(right), kPinned) << box.lower() << " times " << value;
            for (const Real sample : {-kHuge, -1.0 / 3, 0.0, 0.1, 7.0, kHuge})
            {
                const Real free = std::clamp(sample, box.lower(), box.upper());
                expect_pinned(left, {value, tangent}, {value, free});
                expect_pinned(right, {tangent, value}, {free, value});
            }
        }
    }
}

TEST(EnvelopeTest, ProductPinnedEdges)
{
    const Real past = std::nextafter(kCap, kInfinity);
    const Interval beyond = Interval::point(past);
    const Interval two = Interval::point(2.0);
    const Interval all = Interval::entire();
    expect_cases({
        {.x = beyond, .y = all, .rows = {}},
        {.x = all, .y = -beyond, .rows = {}},
        {.x = beyond, .y = {-1.0, 1.0}, .rows = {}},
        {.x = beyond, .y = beyond, .rows = {}},
        {.x = beyond, .y = two, .rows = kPinned},
        {.x = two, .y = beyond, .rows = kPinned},
        {.x = {-0.0, 0.0}, .y = all, .rows = kPinned},
        {.x = two, .y = Interval::empty(), .rows = {}},
        {.x = Interval::empty(), .y = two, .rows = {}},
        {.x = Interval::point(kInfinity), .y = all, .rows = {}},
        {.x = Interval::point(std::nan("")), .y = all, .rows = {}},
    });
}

TEST(EnvelopeTest, ProductCap)
{
    const Real past = std::nextafter(kCap, kInfinity);
    const Interval small(-1.0, 1.0);
    expect_cases({
        {.x = {-kCap, kCap}, .y = {-kCap, kCap}, .rows = kAll},
        {.x = {-1.0, past}, .y = small, .rows = {true, false, false, true}},
        {.x = {-past, 1.0}, .y = small, .rows = {false, true, true, false}},
        {.x = small, .y = {-1.0, past}, .rows = {true, false, true, false}},
        {.x = small, .y = {-past, 1.0}, .rows = {false, true, false, true}},
    });
}

TEST(EnvelopeTest, ProductUnderflow)
{
    const ProductEnvelope positive = product_envelope({kTiniest, 1.0}, {kTiniest, 1.0});
    EXPECT_LT(positive.below[0].lower, 0.0);
    EXPECT_GE(positive.below[0].lower, -kTiniest);
    const ProductEnvelope negative = product_envelope({0.0, kTiniest}, {-kTiniest, 1.0});
    EXPECT_GT(negative.above[0].upper, 0.0);
    EXPECT_LE(negative.above[0].upper, kTiniest);
}
