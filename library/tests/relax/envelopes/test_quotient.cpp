#include "boxes.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/zero.hpp"
#include "exact.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "margin.hpp"
#include "random.hpp"
#include "relax/envelopes/quotient.hpp"
#include "relax/envelopes/row.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <span>
#include <vector>

namespace
{

using biyos::bounded;
using biyos::Interval;
using biyos::is_zero;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::Real;
using biyos::relax::Affine;
using biyos::relax::quotient_envelope;
using biyos::relax::QuotientEnvelope;
using biyos::relax::ratio_envelope;
using biyos::relax::RatioEnvelope;
using biyos::relax::Row;
using biyos::test::admits;
using biyos::test::Box;
using biyos::test::draw_box;
using biyos::test::edge_boxes;
using biyos::test::Engine;
using biyos::test::Exact;
using biyos::test::exact_sum;
using biyos::test::is_free;
using biyos::test::kCap;
using biyos::test::kScales;
using biyos::test::margin_sign;
using biyos::test::pick;
using biyos::test::points_of;
using biyos::test::probes_of;
using biyos::test::Scale;
using biyos::test::Term;
using biyos::test::unit;

constexpr unsigned kSeed = 743;
constexpr int kBoxes = 2000;
constexpr Real kSlack = 16 * kEpsilon;

struct Fraction
{
    Real x;
    Real y;
};

struct Lift
{
    Real x = 1.0;
    Real y = 1.0;
};

std::vector<Row<2>> kept(const std::array<Row<2>, 2> &rows)
{
    std::vector<Row<2>> present;
    std::ranges::remove_copy_if(rows, std::back_inserter(present), is_free<2>);
    return present;
}

std::vector<Row<2>> rows_of(const QuotientEnvelope &envelope)
{
    std::vector<Row<2>> rows = kept(envelope.below);
    std::ranges::copy(kept(envelope.above), std::back_inserter(rows));
    return rows;
}

bool clears(const Exact &rest, Real side, Real divisor, int sense)
{
    if (!bounded(side))
    {
        return true;
    }
    Exact margin = rest;
    margin += Exact(-side) * Exact(divisor);
    const int sign = divisor > 0.0 ? 1 : -1;
    return margin.sign() * sign * sense >= 0;
}

bool holds(const Row<2> &row, Fraction at, Lift lift)
{
    const Real x = at.x * lift.x;
    const Real y = at.y * lift.y;
    const Real first = row.coefficients[0] * lift.y;
    const Real second = row.coefficients[1] * lift.x / lift.y;
    Exact rest = Exact(x) * Exact(y);
    rest += Exact(first) * Exact(x);
    rest += Exact(second) * Exact(y) * Exact(y);
    return clears(rest, row.lower * lift.x, y, 1) && clears(rest, row.upper * lift.x, y, -1);
}

void expect_holds(const Box &box,
                  std::span<const Real> tops,
                  std::span<const Real> bottoms,
                  Lift lift = {})
{
    const std::vector<Row<2>> rows = rows_of(quotient_envelope(box[0] / box[1], box[1]));
    for (const Real x : tops)
    {
        for (const Real y : bottoms)
        {
            const auto inside = [x, y, lift](const Row<2> &row)
            { return is_zero(y) || holds(row, {x, y}, lift); };
            EXPECT_TRUE(std::ranges::all_of(rows, inside))
                << x << " / " << y << " with y in [" << box[1].lower() << ", " << box[1].upper()
                << "]";
        }
    }
}

bool admits_value(const std::array<Row<2>, 2> &rows, Fraction at, Real w)
{
    return std::ranges::all_of(kept(rows),
                               [at, w](const Row<2> &row)
                               { return admits(row, {at.x, 1.0}, {w, at.y}); });
}

Real eighth(Engine &engine)
{
    return static_cast<Real>(pick(engine, 65)) / 8 - 4;
}

Affine draw_bottom(Engine &engine)
{
    const Real slope = eighth(engine);
    return {.slope = is_zero(slope) ? 1.0 : slope, .constant = eighth(engine)};
}

Interval reciprocal_of(Affine bottom, Interval x)
{
    const Interval divisor = Interval::point(bottom.slope) * x + Interval::point(bottom.constant);
    return Interval::point(1.0) / divisor;
}

bool holds(const Row<1> &row, Affine top, Affine bottom, Real x)
{
    const Real divisor = bottom.slope * x + bottom.constant;
    const std::vector<Term> sum{
        {top.slope, x},
        {top.constant, 1.0},
        {row.coefficients[0], 1.0},
    };
    const Exact rest = exact_sum(sum);
    return clears(rest, row.lower, divisor, 1) && clears(rest, row.upper, divisor, -1);
}

bool all_free(const RatioEnvelope &envelope)
{
    return is_free(envelope.below) && is_free(envelope.above);
}

}

TEST(EnvelopeTest, QuotientCutsNoPoint)
{
    Engine engine(kSeed);
    for (int k = 0; k < kBoxes; ++k)
    {
        const Interval x = draw_box(engine);
        const Interval size = abs(draw_box(engine));
        const Interval y = pick(engine, 2) == 0 ? size : -size;
        expect_holds({x, y}, points_of(x, engine), points_of(y, engine));
    }
}

TEST(EnvelopeTest, QuotientEdges)
{
    for (const Scale &top : kScales)
    {
        for (const Scale &bottom : kScales)
        {
            const Lift lift{.x = top.lift, .y = bottom.lift};
            for (const Interval x : edge_boxes(top.size))
            {
                for (const Interval y : edge_boxes(bottom.size))
                {
                    expect_holds({x, y}, probes_of(x, top.size), probes_of(y, bottom.size), lift);
                }
            }
        }
    }
}

TEST(EnvelopeTest, QuotientSides)
{
    constexpr Real kStep = 1e-3;
    const Interval x(-1.0, 3.0);
    for (const Interval y : {Interval(1.0, 2.0), Interval(-2.0, -1.0)})
    {
        const QuotientEnvelope envelope = quotient_envelope(x / y, y);
        EXPECT_EQ(kept(envelope.below).size(), 2);
        EXPECT_EQ(kept(envelope.above).size(), 2);
        EXPECT_FALSE(envelope.branch.has_value());
        for (const Fraction at : {Fraction{-1.0, y.lower()}, {3.0, y.lower()}, {0.5, y.upper()}})
        {
            const Real w = at.x / at.y;
            EXPECT_FALSE(admits_value(envelope.below, at, w - kStep));
            EXPECT_TRUE(admits_value(envelope.below, at, w + kStep));
            EXPECT_FALSE(admits_value(envelope.above, at, w + kStep));
            EXPECT_TRUE(admits_value(envelope.above, at, w - kStep));
        }
    }
}

TEST(EnvelopeTest, QuotientZeroEnd)
{
    struct Case
    {
        Interval x;
        Interval y;
        std::size_t below;
        std::size_t above;
    };
    const std::vector<Case> cases{
        {.x = {1.0, 2.0}, .y = {0.0, 1.0}, .below = 1, .above = 1},
        {.x = {1.0, 2.0}, .y = {-1.0, 0.0}, .below = 1, .above = 1},
        {.x = {-1.0, 2.0}, .y = {0.0, 1.0}, .below = 0, .above = 0},
        {.x = {-1.0, 2.0}, .y = {-1.0, -0.0}, .below = 0, .above = 0},
        {.x = {1.0, 2.0}, .y = {0.0, 0.0}, .below = 0, .above = 0},
        {.x = Interval::empty(), .y = {1.0, 2.0}, .below = 0, .above = 0},
        {.x = {1.0, 2.0}, .y = Interval::empty(), .below = 0, .above = 0},
    };
    for (const auto &[x, y, below, above] : cases)
    {
        const QuotientEnvelope envelope = quotient_envelope(x / y, y);
        EXPECT_EQ(kept(envelope.below).size(), below) << x.lower() << ", " << y.lower();
        EXPECT_EQ(kept(envelope.above).size(), above) << x.lower() << ", " << y.lower();
        EXPECT_FALSE(envelope.branch.has_value());
    }
}

TEST(EnvelopeTest, QuotientAcrossZero)
{
    for (const Interval w : {Interval::entire(), Interval(-5.0, 5.0)})
    {
        const QuotientEnvelope envelope = quotient_envelope(w, {-1.0, 1.0});
        EXPECT_TRUE(rows_of(envelope).empty());
        ASSERT_TRUE(envelope.branch.has_value());
        EXPECT_TRUE(is_zero(*envelope.branch));
    }
}

TEST(EnvelopeTest, RatioCutsNoPoint)
{
    Engine engine(kSeed);
    for (int k = 0; k < kBoxes; ++k)
    {
        const Affine top{.slope = unit(engine) - 0.5, .constant = 4 * unit(engine) - 2};
        const Affine bottom = draw_bottom(engine);
        const Real first = eighth(engine);
        const Interval box(first, first + static_cast<Real>(pick(engine, 9)) / 8);
        const RatioEnvelope envelope = ratio_envelope(top, bottom, reciprocal_of(bottom, box));
        for (int step = 0; step <= 8; ++step)
        {
            const Real x = std::lerp(box.lower(), box.upper(), step / 8.0);
            if (!is_zero(bottom.slope * x + bottom.constant))
            {
                EXPECT_TRUE(holds(envelope.below, top, bottom, x)) << k << ", " << x;
                EXPECT_TRUE(holds(envelope.above, top, bottom, x)) << k << ", " << x;
            }
        }
    }
}

TEST(EnvelopeTest, RatioTight)
{
    for (const Interval reciprocal : {Interval(1.0 / 3, 0.5), Interval(-2.0, -1.0)})
    {
        const auto [below, above] = ratio_envelope({.slope = 1.0, .constant = 1.0},
                                                   {.slope = 1.0, .constant = 2.0},
                                                   reciprocal);
        for (const Real r : {reciprocal.lower(), reciprocal.upper()})
        {
            EXPECT_NEAR(below.lower - below.coefficients[0] * r, 1.0 - r, kSlack);
            EXPECT_NEAR(above.upper - above.coefficients[0] * r, 1.0 - r, kSlack);
        }
    }
}

TEST(EnvelopeTest, RatioConstant)
{
    const Affine top{.slope = 0.0, .constant = 0.1};
    const auto [below, above] =
        ratio_envelope(top, {.slope = 2.0, .constant = 1.0}, {1.0, kInfinity});
    EXPECT_EQ(margin_sign(below, {0.1, 3.0}, {3.0}), 0);
    EXPECT_EQ(margin_sign(above, {0.1, 3.0}, {3.0}), 0);
}

TEST(EnvelopeTest, RatioDropped)
{
    const Affine one{.slope = 1.0, .constant = 1.0};
    const Affine two{.slope = 1.0, .constant = 2.0};
    const Interval near(0.25, 0.5);
    EXPECT_FALSE(all_free(ratio_envelope(one, two, near)));
    EXPECT_FALSE(all_free(ratio_envelope(one, two, {0.25, kInfinity})));
    EXPECT_TRUE(all_free(ratio_envelope(one, two, {-1.0, 1.0})));
    EXPECT_TRUE(all_free(ratio_envelope(one, two, Interval::empty())));
    EXPECT_TRUE(all_free(ratio_envelope({.slope = 1.0, .constant = 3 * kCap}, two, near)));
    EXPECT_TRUE(all_free(ratio_envelope({.slope = 1.0, .constant = std::nan("")}, two, near)));
    EXPECT_TRUE(all_free(ratio_envelope(one, {.slope = 0.0, .constant = 2.0}, near)));
}

TEST(EnvelopeTest, RatioOverflow)
{
    const Affine top{.slope = 1e300, .constant = 1.0};
    const Affine bottom{.slope = 1e-300, .constant = 0.0};
    const RatioEnvelope envelope = ratio_envelope(top, bottom, {1.0, 2.0});
    EXPECT_TRUE(is_free(envelope.above));
    EXPECT_TRUE(is_zero(envelope.above.coefficients[0]));
}
