#include "bounds.hpp"
#include "boxes.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "curves.hpp"
#include "envelopes.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/node.hpp"
#include "margin.hpp"
#include "random.hpp"
#include "relax/envelopes/row.hpp"
#include "relax/envelopes/unary.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <span>
#include <vector>

namespace
{

using biyos::bounded;
using biyos::Interval;
using biyos::kInfinity;
using biyos::Operator;
using biyos::Real;
using biyos::relax::Row;
using biyos::relax::UnaryEnvelope;
using biyos::test::admits_all;
using biyos::test::Curve;
using biyos::test::curve_text;
using biyos::test::curves;
using biyos::test::domain_of;
using biyos::test::draw_box;
using biyos::test::draw_span;
using biyos::test::Engine;
using biyos::test::envelope_of;
using biyos::test::Function;
using biyos::test::graph_over;
using biyos::test::has_curve;
using biyos::test::interval_text;
using biyos::test::is_free;
using biyos::test::kSlack;
using biyos::test::rows_of;
using biyos::test::Sample;
using biyos::test::steepness;
using biyos::test::touches;

using Rows = std::vector<Row<1>>;

constexpr unsigned kSeed = 713;
constexpr int kBoxes = 60;
constexpr int kHalvings = 8;
constexpr Real kTurn = 1e-2;
constexpr Real kSmoothShrink = 0.3;
constexpr Real kRootShrink = 0.72;
constexpr Interval kPart{0.25, 2.0};

Real margin_at(const Row<1> &row, const Sample &sample)
{
    const Real side = sample.value + row.coefficients[0] * sample.x;
    return bounded(row.lower) ? side - row.lower : row.upper - side;
}

bool turns_into(const Row<1> &row, const Sample &end, std::span<const Sample> samples)
{
    const Real turn = kTurn * (std::max)(1.0, steepness(samples));
    const auto cut = [&](const Sample &sample)
    {
        const Real distance = std::fabs(sample.x - end.x);
        return distance > 0.0 && margin_at(row, sample) <= turn * distance;
    };
    return std::ranges::any_of(samples, cut);
}

void expect_support(const Row<1> &row, const Sample &end, std::span<const Sample> samples)
{
    if (is_free(row))
    {
        return;
    }
    EXPECT_TRUE(touches(row, end, samples)) << "leaves the end " << end.x;
    EXPECT_TRUE(turns_into(row, end, samples)) << "is loose from the end " << end.x;
}

Real least_margin(const std::array<Row<1>, 2> &rows, const Sample &sample)
{
    Real least = kInfinity;
    for (const Row<1> &row : rows)
    {
        least = is_free(row) ? least : (std::min)(least, margin_at(row, sample));
    }
    return least;
}

Real gap_at(const UnaryEnvelope &envelope, const Sample &sample)
{
    const bool convex = bounded(envelope.curve.lower());
    const bool concave = bounded(envelope.curve.upper());
    const Real below = convex ? 0.0 : least_margin(envelope.below, sample);
    const Real above = concave ? 0.0 : least_margin(envelope.above, sample);
    return below + above;
}

Real gap_over(const Curve &curve, Interval box, Real x)
{
    Function function(curve);
    return gap_at(envelope_of(curve, box), {x, function.at(x)});
}

struct Bend
{
    Real rise;
    Real slack;
};

Bend bend_of(std::span<const Sample> samples)
{
    const Sample &first = samples.front();
    const Sample &last = samples.back();
    const Sample &middle = samples[samples.size() / 2];
    const Real weight = (middle.x - first.x) / (last.x - first.x);
    const Real size = std::fabs(first.value) + std::fabs(middle.value) + std::fabs(last.value);
    return {
        .rise = std::lerp(first.value, last.value, weight) - middle.value,
        .slack = kSlack * size,
    };
}

void expect_line(const Row<1> &row, Real slope, Real height)
{
    const Real slack = kSlack * (std::fabs(slope) + std::fabs(height));
    EXPECT_NEAR(row.coefficients[0], -slope, slack);
    EXPECT_NEAR(bounded(row.lower) ? row.lower : row.upper, height, slack);
}

}

TEST(EnvelopeTest, UnaryCutsNoPoint)
{
    Engine engine(kSeed);
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        for (int k = 0; k < kBoxes; ++k)
        {
            const Interval wide = meet(draw_box(engine), domain_of(curve));
            for (const Interval box : {wide, draw_span(curve, engine)})
            {
                const std::vector<Sample> samples = graph_over(curve, box);
                for (const Row<1> &row : rows_of(envelope_of(curve, box)))
                {
                    EXPECT_TRUE(admits_all(row, samples)) << interval_text(box);
                }
            }
        }
    }
}

TEST(EnvelopeTest, UnarySupportsTouch)
{
    Engine engine(kSeed);
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        for (int k = 0; k < kBoxes; ++k)
        {
            const Interval box = draw_span(curve, engine);
            SCOPED_TRACE(interval_text(box));
            const std::vector<Sample> samples = graph_over(curve, box);
            const UnaryEnvelope envelope = envelope_of(curve, box);
            expect_support(envelope.below[0], samples.front(), samples);
            expect_support(envelope.below[1], samples.back(), samples);
            expect_support(envelope.above[0], samples.front(), samples);
            expect_support(envelope.above[1], samples.back(), samples);
        }
    }
}

TEST(EnvelopeTest, UnarySecantTouchesEnds)
{
    Engine engine(kSeed);
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        for (int k = 0; k < kBoxes; ++k)
        {
            const Interval box = draw_span(curve, engine);
            const std::vector<Sample> samples = graph_over(curve, box);
            const UnaryEnvelope envelope = envelope_of(curve, box);
            for (const Row<1> &row : has_curve(envelope) ? rows_of(envelope) : Rows{})
            {
                EXPECT_TRUE(touches(row, samples.front(), samples)) << interval_text(box);
                EXPECT_TRUE(touches(row, samples.back(), samples)) << interval_text(box);
            }
        }
    }
}

TEST(EnvelopeTest, UnaryGapShrinks)
{
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        const Interval part = meet(domain_of(curve), kPart);
        const Real middle = std::midpoint(part.lower(), part.upper());
        Real width = (part.upper() - part.lower()) / 2.0;
        Real gap = gap_over(curve, {middle - width / 2.0, middle + width / 2.0}, middle);
        for (int k = 0; k < kHalvings; ++k)
        {
            width /= 2.0;
            const Interval box(middle - width / 2.0, middle + width / 2.0);
            const Real next = gap_over(curve, box, middle);
            EXPECT_LE(next, kSmoothShrink * gap + kSlack) << interval_text(box);
            gap = next;
        }
    }
}

TEST(EnvelopeTest, UnaryGapShrinksAcrossOrigin)
{
    for (const Curve &curve : curves())
    {
        const Interval box(-0.25, 0.5);
        if (domain_of(curve).lower() >= 0.0 || envelope_of(curve, box).branch.has_value())
        {
            continue;
        }
        SCOPED_TRACE(curve_text(curve));
        Real scale = 1.0;
        Real gap = gap_over(curve, box, 0.125);
        for (int k = 0; k < kHalvings; ++k)
        {
            scale /= 2.0;
            const Interval part(scale * box.lower(), scale * box.upper());
            const Real next = gap_over(curve, part, scale * 0.125);
            EXPECT_LE(next, kRootShrink * gap + kSlack) << interval_text(part);
            gap = next;
        }
    }
}

TEST(EnvelopeTest, UnaryCurveSides)
{
    Engine engine(kSeed);
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        for (int k = 0; k < kBoxes; ++k)
        {
            const Interval box = draw_span(curve, engine);
            const Interval sides = envelope_of(curve, box).curve;
            const Bend bend = bend_of(graph_over(curve, box));
            EXPECT_TRUE(!bounded(sides.lower()) || bend.rise >= -bend.slack) << interval_text(box);
            EXPECT_TRUE(!bounded(sides.upper()) || bend.rise <= bend.slack) << interval_text(box);
        }
    }
}

TEST(EnvelopeTest, UnaryInflection)
{
    const Curve cube{Operator::ConstantPower, 3.0};
    const UnaryEnvelope wide = envelope_of(cube, {-1.0, 3.0});
    expect_line(wide.below[0], 0.75, -0.25);
    expect_line(wide.below[1], 27.0, -54.0);
    expect_line(wide.above[0], 7.0, 6.0);
    EXPECT_TRUE(is_free(wide.above[1]));

    const UnaryEnvelope narrow = envelope_of(cube, {-1.0, 0.25});
    expect_line(narrow.below[0], 0.8125, -0.1875);
    EXPECT_TRUE(is_free(narrow.below[1]));
    expect_line(narrow.above[0], 3.0, 2.0);
    expect_line(narrow.above[1], 0.046875, 0.00390625);
}
