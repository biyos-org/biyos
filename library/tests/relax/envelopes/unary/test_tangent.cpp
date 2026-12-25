#include "bounds.hpp"
#include "boxes.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "curves.hpp"
#include "envelopes.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/node.hpp"
#include "margin.hpp"
#include "random.hpp"
#include "relax/envelopes/row.hpp"
#include "relax/envelopes/unary/unary.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <vector>

namespace
{

using biyos::Interval;
using biyos::kInfinity;
using biyos::Operator;
using biyos::Real;
using biyos::relax::Row;
using biyos::relax::unary_tangent;
using biyos::test::admits_all;
using biyos::test::Curve;
using biyos::test::curve_text;
using biyos::test::curves;
using biyos::test::draw_span;
using biyos::test::Engine;
using biyos::test::envelope_of;
using biyos::test::Function;
using biyos::test::graph_over;
using biyos::test::has_curve;
using biyos::test::interval_text;
using biyos::test::is_free;
using biyos::test::kCap;
using biyos::test::kSlack;
using biyos::test::Sample;
using biyos::test::steepness;
using biyos::test::touches;
using biyos::test::unit;

constexpr unsigned kSeed = 719;
constexpr int kBoxes = 60;
constexpr Real kNaN = std::numeric_limits<Real>::quiet_NaN();

struct Case
{
    Curve curve;
    Interval box;
    Real at;
};

Row<1> tangent_of(const Curve &curve, Interval box, Real at)
{
    return unary_tangent(curve.op, curve.exponent, box, at);
}

void expect_refused(const std::vector<Case> &cases)
{
    for (const auto &[curve, box, at] : cases)
    {
        EXPECT_TRUE(is_free(tangent_of(curve, box, at)))
            << curve_text(curve) << " on " << interval_text(box) << " at " << at;
    }
}

}

TEST(EnvelopeTest, TangentTouchesAndCutsNoPoint)
{
    Engine engine(kSeed);
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        Function function(curve);
        for (int k = 0; k < kBoxes; ++k)
        {
            const Interval box = draw_span(curve, engine);
            const Real at = std::lerp(box.lower(), box.upper(), 0.1 + 0.8 * unit(engine));
            const Row<1> row = tangent_of(curve, box, at);
            const std::vector<Sample> samples = graph_over(curve, box);
            SCOPED_TRACE(interval_text(box));
            const bool wanted = has_curve(envelope_of(curve, box));
            EXPECT_TRUE(wanted || is_free(row));
            if (wanted && steepness(samples) < kCap)
            {
                EXPECT_FALSE(is_free(row));
                EXPECT_TRUE(touches(row, {at, function.at(at)}, samples));
            }
            EXPECT_TRUE(admits_all(row, samples));
        }
    }
}

TEST(EnvelopeTest, TangentOnHalfLine)
{
    const Curve exponential{Operator::Exp, 0.0};
    const Row<1> below = tangent_of(exponential, {-kInfinity, 1.0}, 0.0);
    EXPECT_NEAR(below.coefficients[0], -1.0, kSlack);
    EXPECT_NEAR(below.lower, 1.0, kSlack);
    EXPECT_TRUE(admits_all(below, graph_over(exponential, {-1e300, 1.0})));

    const Curve logarithm{Operator::Log, 0.0};
    const Row<1> above = tangent_of(logarithm, {1.0, kInfinity}, 2.0);
    EXPECT_NEAR(above.coefficients[0], -0.5, kSlack);
    EXPECT_NEAR(above.upper, std::log(2.0) - 1.0, kSlack);
    EXPECT_TRUE(admits_all(above, graph_over(logarithm, {1.0, 1e300})));
}

TEST(EnvelopeTest, TangentRefused)
{
    const Curve square{Operator::ConstantPower, 2.0};
    const Curve cube{Operator::ConstantPower, 3.0};
    const Curve inverse{Operator::ConstantPower, -1.0};
    expect_refused({
        {square, {0.0, 1.0}, 1.5},
        {square, {0.0, 1.0}, -0.5},
        {square, {0.0, 1.0}, kNaN},
        {square, {0.0, kInfinity}, kInfinity},
        {square, Interval::entire(), 1.0},
        {square, Interval::empty(), 0.0},
        {cube, {-1.0, 1.0}, 0.5},
        {inverse, {-1.0, 1.0}, 0.5},
        {{Operator::Negation, 0.0}, {0.0, 1.0}, 0.5},
        {{Operator::Abs, 0.0}, {-1.0, 1.0}, 0.5},
        {{Operator::Sqrt, 0.0}, {0.0, 1.0}, 0.0},
        {{Operator::Log, 0.0}, {0.0, 1.0}, 0.0},
        {{Operator::Log, 0.0}, {-1.0, 1.0}, 0.5},
        {{Operator::Exp, 0.0}, {0.0, 40.0}, 39.0},
    });
}
