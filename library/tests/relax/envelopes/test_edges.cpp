#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "curves.hpp"
#include "envelopes.hpp"
#include "expr/analysis/curvature/outline.hpp"
#include "expr/analysis/curvature/shape.hpp"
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
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace
{

using biyos::Arc;
using biyos::bounded;
using biyos::Interval;
using biyos::kInfinity;
using biyos::kTiniest;
using biyos::Operator;
using biyos::outline_of;
using biyos::Real;
using biyos::relax::Places;
using biyos::relax::places_of;
using biyos::relax::Row;
using biyos::relax::UnaryEnvelope;
using biyos::relax::within_cap;
using biyos::test::Curve;
using biyos::test::curve_text;
using biyos::test::curves;
using biyos::test::draw_span;
using biyos::test::Engine;
using biyos::test::envelope_of;
using biyos::test::graph_over;
using biyos::test::has_curve;
using biyos::test::interval_text;
using biyos::test::is_free;
using biyos::test::kSlack;
using biyos::test::margin_sign;
using biyos::test::rows_of;
using biyos::test::Sample;
using biyos::test::touches;

constexpr unsigned kSeed = 727;
constexpr int kBoxes = 200;
constexpr std::int64_t kFarQuarter = 0x4000000002;
constexpr Real kHalfPi = 0x1.921fb54442d18p+0;
constexpr Real kPastHalfPi = 0x1.921fb54442d19p+0;
constexpr Real kPi = 0x1.921fb54442d18p+1;
constexpr Real kTwoPi = 0x1.921fb54442d18p+2;
constexpr Interval kWide{-1e300, 1e300};
constexpr Interval kNear{-3.0, 3.0};

struct Case
{
    Curve curve;
    Interval box;
};

struct Cut
{
    Curve curve;
    Interval box;
    Real branch;
};

std::vector<Interval> edge_boxes()
{
    return {
        {0.0, 0.0},
        {-0.0, -0.0},
        {0.5, 0.5},
        {-0.5, -0.5},
        {1.0, std::nextafter(1.0, 2.0)},
        {std::nextafter(-1.0, -2.0), -1.0},
        {-kTiniest, kTiniest},
        {0.0, 1e-310},
        {-1e-310, -0.0},
        {-0.0, 1.0},
        {-1.0, -0.0},
        {-1.0, 1.0},
        {1.0, 2.0},
        {0.0, kHalfPi},
        {-kHalfPi, kHalfPi},
        {kHalfPi, kPastHalfPi},
        {0.0, kPi},
        {-1e-300, 1e300},
        {-1e300, 1e300},
        {1e300, 2e300},
        {-kInfinity, -1.0},
        {-kInfinity, 1.0},
        {-1.0, kInfinity},
        {1.0, kInfinity},
        {0.0, kInfinity},
        Interval::entire(),
        Interval::empty(),
    };
}

bool cuts(const Row<1> &row, std::span<const Sample> samples)
{
    const auto outside = [&row](const Sample &sample)
    { return margin_sign(row, {sample.value, 1.0}, {sample.x}, {-4.0, kTiniest}) < 0; };
    return std::ranges::any_of(samples, outside);
}

bool is_silent(const UnaryEnvelope &envelope)
{
    return rows_of(envelope).empty() && !has_curve(envelope);
}

void expect_silent(const std::vector<Case> &cases)
{
    for (const auto &[curve, box] : cases)
    {
        const UnaryEnvelope envelope = envelope_of(curve, box);
        EXPECT_TRUE(is_silent(envelope)) << curve_text(curve) << " on " << interval_text(box);
        EXPECT_FALSE(envelope.branch.has_value())
            << curve_text(curve) << " on " << interval_text(box);
    }
}

int last_used(const std::array<Row<1>, 2> &rows)
{
    return is_free(rows[1]) ? static_cast<int>(!is_free(rows[0])) : 2;
}

Places used_places(const Curve &curve, Engine &engine)
{
    Places used;
    for (int k = 0; k < kBoxes; ++k)
    {
        const UnaryEnvelope envelope = envelope_of(curve, draw_span(curve, engine));
        used.below = (std::max)(used.below, last_used(envelope.below));
        used.above = (std::max)(used.above, last_used(envelope.above));
        used.curve = used.curve || has_curve(envelope);
    }
    return used;
}

}

TEST(EnvelopeTest, UnaryEdgeBoxes)
{
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        for (const Interval box : edge_boxes())
        {
            SCOPED_TRACE(interval_text(box));
            const std::vector<Row<1>> rows = rows_of(envelope_of(curve, box));
            for (const Interval part : {meet(box, kWide), meet(box, kNear)})
            {
                const std::vector<Sample> samples = graph_over(curve, part);
                for (const Row<1> &row : rows)
                {
                    EXPECT_TRUE(within_cap(row.coefficients[0]));
                    EXPECT_FALSE(cuts(row, samples)) << row.coefficients[0];
                }
            }
        }
    }
}

TEST(EnvelopeTest, UnaryPoint)
{
    for (const Curve &curve : curves())
    {
        const Real at = curve.op == Operator::Acosh ? 1.5 : 0.5;
        EXPECT_FALSE(is_silent(envelope_of(curve, {at, at}))) << curve_text(curve);
    }
}

TEST(EnvelopeTest, UnaryPointAtVerticalEnd)
{
    const std::vector<Case> cases{
        {{Operator::Sqrt, 0.0}, {0.0, 0.0}},
        {{Operator::Entropy, 0.0}, {0.0, 0.0}},
        {{Operator::Asin, 0.0}, {1.0, 1.0}},
        {{Operator::Acos, 0.0}, {-1.0, -1.0}},
        {{Operator::Acosh, 0.0}, {1.0, 1.0}},
    };
    for (const auto &[curve, box] : cases)
    {
        EXPECT_FALSE(rows_of(envelope_of(curve, box)).empty()) << curve_text(curve);
    }
}

TEST(EnvelopeTest, UnaryInsideBreak)
{
    const Curve sine{Operator::Sin, 0.0};
    const Real above = std::nextafter(kPi, 4.0);
    const std::vector<Row<1>> rows = rows_of(envelope_of(sine, {kPi, above}));
    EXPECT_EQ(rows.size(), 2U);
    for (const Row<1> &row : rows)
    {
        EXPECT_FALSE(cuts(row, graph_over(sine, {kPi, above})));
    }
}

TEST(EnvelopeTest, UnaryPartEnd)
{
    const Curve sine{Operator::Sin, 0.0};
    const Arc arc = outline_of(sine.op, sine.exponent).arc(kFarQuarter);
    const Interval box(arc.outer.lower(), arc.inner.upper());
    const Real at = arc.inner.lower();
    const Row<1> row = envelope_of(sine, box).below[0];
    EXPECT_NEAR(row.coefficients[0], -std::cos(at), kSlack);
    EXPECT_TRUE(touches(row, {at, std::sin(at)}, graph_over(sine, box)));
}

TEST(EnvelopeTest, UnaryBranch)
{
    const Curve tangent{Operator::Tan, 0.0};
    const Curve inverse{Operator::ConstantPower, -1.0};
    const std::vector<Cut> cases{
        {tangent, {1.0, 2.0}, kHalfPi},
        {tangent, {1.0, kInfinity}, kHalfPi},
        {tangent, {kHalfPi, 2.0}, kPastHalfPi},
        {tangent, {-kInfinity, 1.0}, -kPastHalfPi},
        {inverse, {-1.0, 2.0}, 0.0},
        {inverse, Interval::entire(), 0.0},
        {{Operator::ConstantPower, -2.0}, {-1.0, 2.0}, 0.0},
        {{Operator::Log, 0.0}, {-1.0, 1.0}, 0.0},
        {{Operator::Sqrt, 0.0}, {-1.0, 1.0}, 0.0},
        {{Operator::Asin, 0.0}, {-2.0, 0.0}, -1.0},
        {{Operator::Asin, 0.0}, {0.0, 2.0}, 1.0},
    };
    for (const auto &[curve, box, branch] : cases)
    {
        SCOPED_TRACE(curve_text(curve) + " on " + interval_text(box));
        const UnaryEnvelope envelope = envelope_of(curve, box);
        EXPECT_TRUE(is_silent(envelope));
        ASSERT_TRUE(envelope.branch.has_value());
        EXPECT_EQ(*envelope.branch, branch);
    }
}

TEST(EnvelopeTest, UnaryOutsideDomain)
{
    expect_silent({
        {{Operator::Log, 0.0}, {-2.0, -1.0}},
        {{Operator::Log, 0.0}, {-1.0, 0.0}},
        {{Operator::Log, 0.0}, {0.0, 0.0}},
        {{Operator::Asin, 0.0}, {2.0, 3.0}},
        {{Operator::ConstantPower, -1.0}, {0.0, 0.0}},
        {{Operator::Exp, 0.0}, Interval::empty()},
    });
}

TEST(EnvelopeTest, UnaryOpenEnds)
{
    const Curve logarithm{Operator::Log, 0.0};
    for (const Real lower : {0.0, -0.0})
    {
        const UnaryEnvelope envelope = envelope_of(logarithm, {lower, 1.0});
        EXPECT_TRUE(rows_of(envelope).empty());
        EXPECT_TRUE(bounded(envelope.curve.upper()));
        EXPECT_FALSE(envelope.branch.has_value());
    }
    const UnaryEnvelope envelope = envelope_of({Operator::Atanh, 0.0}, {-1.0, 0.5});
    EXPECT_FALSE(envelope.branch.has_value());
    EXPECT_EQ(rows_of(envelope).size(), 1U);
    EXPECT_FALSE(is_free(envelope.above[1]));
}

TEST(EnvelopeTest, UnaryPeriod)
{
    const Curve sine{Operator::Sin, 0.0};
    const Curve cosine{Operator::Cos, 0.0};
    const Real under = std::nextafter(kTwoPi, 0.0);
    EXPECT_FALSE(is_silent(envelope_of(sine, {0.0, under})));
    EXPECT_FALSE(is_silent(envelope_of(cosine, {-1.0, under - 1.5})));
    expect_silent({
        {sine, {0.0, std::nextafter(kTwoPi, 7.0)}},
        {sine, {-10.0, 10.0}},
        {sine, {0.0, kInfinity}},
        {cosine, Interval::entire()},
        {cosine, {1e300, 2e300}},
    });
}

TEST(EnvelopeTest, UnaryCap)
{
    const UnaryEnvelope steep = envelope_of({Operator::Exp, 0.0}, {0.0, 40.0});
    EXPECT_TRUE(rows_of(steep).empty());
    EXPECT_TRUE(bounded(steep.curve.lower()));
    EXPECT_EQ(rows_of(envelope_of({Operator::Exp, 0.0}, {0.0, 20.0})).size(), 1U);
}

TEST(EnvelopeTest, UnaryPlaces)
{
    Engine engine(kSeed);
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        const Places places = places_of(curve.op, curve.exponent);
        const Places used = used_places(curve, engine);
        EXPECT_EQ(used.below, places.below);
        EXPECT_EQ(used.above, places.above);
        EXPECT_EQ(used.curve, places.curve);
    }
}

TEST(EnvelopeTest, UnaryOtherOperators)
{
    for (const Operator op : {Operator::Product, Operator::Division, Operator::PiecewiseLinear})
    {
        expect_silent({{{op, 0.0}, {0.0, 1.0}}});
        const Places places = places_of(op, 0.0);
        EXPECT_EQ(places.below + places.above, 0);
        EXPECT_FALSE(places.curve);
    }
}
