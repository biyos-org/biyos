#include "bounds.hpp"
#include "chords.hpp"
#include "core/numbers.hpp"
#include "curves.hpp"
#include "expr/analysis/curvature/bends.hpp"
#include "expr/analysis/curvature/outline.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "expr/graph/node.hpp"
#include "random.hpp"
#include "sampling.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <string>
#include <vector>

namespace
{

using biyos::Arc;
using biyos::Arcs;
using biyos::Curvature;
using biyos::falls;
using biyos::Interval;
using biyos::is_concave;
using biyos::is_convex;
using biyos::is_point;
using biyos::kLibmUlps;
using biyos::meet;
using biyos::Monotonicity;
using biyos::Operator;
using biyos::Outline;
using biyos::outline_of;
using biyos::Profile;
using biyos::Real;
using biyos::rises;
using biyos::shifted;
using biyos::test::box_of;
using biyos::test::Curve;
using biyos::test::curve_text;
using biyos::test::curves;
using biyos::test::Engine;
using biyos::test::exact;
using biyos::test::Function;
using biyos::test::interval_text;
using biyos::test::is_curve;
using biyos::test::kHalfPiUp;
using biyos::test::kPiUp;
using biyos::test::operators;
using biyos::test::text;
using biyos::test::unit;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNotNumber = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kEpsilon = std::numeric_limits<Real>::epsilon();
constexpr Real kPi = std::numbers::pi;
constexpr Real kHalfPi = kPi / 2;
constexpr Real kFar = 0x1p52;
constexpr Real kTiny = 0x1p-1000;
constexpr Real kStep = 0x1p-13;
constexpr Real kMargin = 2.0;
constexpr Real kNoise = 4.0 * (kLibmUlps + 1) * kEpsilon;
constexpr Real kHuge = 0x1p40;
constexpr int kDraws = 32;
constexpr int kBoxes = 200;
constexpr int kLattice = 40;
constexpr int kTightSteps = 4;
constexpr std::uint64_t kSeed = 20261224;
constexpr std::array kPlaces{-3.0, -1.0, -0.5, 0.0, 0.25, 0.5, 1.0, 1.5, 3.0};

Outline outline_of(const Curve &curve)
{
    return outline_of(curve.op, curve.exponent);
}

std::vector<Interval> windows_of(const Outline &outline)
{
    if (outline.period().has_value())
    {
        return {{-20.0, 20.0}, {1000.0, 1010.0}};
    }
    return {{-3.0, 3.0}};
}

Curvature curvature_of(Real bend, Real noise)
{
    if (std::fabs(bend) <= noise)
    {
        return Curvature::Affine;
    }
    return bend > 0.0 ? Curvature::Convex : Curvature::Concave;
}

Monotonicity monotonicity_of(Real rise, Real noise)
{
    if (std::fabs(rise) <= noise)
    {
        return Monotonicity::Constant;
    }
    return rise > 0.0 ? Monotonicity::Nondecreasing : Monotonicity::Nonincreasing;
}

void expect_differences(Function &function, const Arc &arc, Real x)
{
    SCOPED_TRACE("at " + text(x));
    const Real below = function.at(x - kStep);
    const Real here = function.at(x);
    const Real above = function.at(x + kStep);
    const Real noise = kNoise * (std::max)({std::fabs(below), std::fabs(here), std::fabs(above)});
    const Real bend = (above - here) - (here - below);
    EXPECT_EQ(arc.curvature, curvature_of(bend, noise));
    EXPECT_EQ(arc.monotonicity, monotonicity_of(above - below, noise));
}

void expect_arc(Function &function, const Arc &arc, Interval window, Engine &engine)
{
    const Interval inside = meet(arc.inner, window);
    const Real first = std::ceil(inside.lower() / kStep) + kMargin;
    const Real last = std::floor(inside.upper() / kStep) - kMargin;
    ASSERT_LT(first, last);
    expect_differences(function, arc, first * kStep);
    expect_differences(function, arc, last * kStep);
    for (int draw = 0; draw < kDraws; ++draw)
    {
        const Real tick = std::floor(first + (last - first) * unit(engine));
        expect_differences(function, arc, tick * kStep);
    }
}

void expect_end(Function &function, Real end, bool open)
{
    SCOPED_TRACE("end " + text(end));
    const bool reached = std::isfinite(end) && std::fabs(function.at(end)) < kHuge;
    EXPECT_EQ(open, std::isfinite(end) && !reached);
}

void expect_undefined(Function &function, Real value)
{
    if (std::isfinite(value))
    {
        EXPECT_TRUE(std::isnan(function.at(value))) << text(value);
    }
}

void expect_claims(const Profile &profile, const Arc &arc)
{
    EXPECT_TRUE(!is_convex(profile.curvature) || is_convex(arc.curvature));
    EXPECT_TRUE(!is_concave(profile.curvature) || is_concave(arc.curvature));
    EXPECT_TRUE(!rises(profile.argument.monotonicity) || rises(arc.monotonicity));
    EXPECT_TRUE(!falls(profile.argument.monotonicity) || falls(arc.monotonicity));
}

void expect_covered(const Outline &outline, Interval box)
{
    SCOPED_TRACE("box " + interval_text(box));
    const Arcs arcs = outline.arcs(box);
    const Interval inside = meet(box, outline.domain().closure);
    if (arcs.empty() || is_point(inside))
    {
        return;
    }
    EXPECT_LE(outline.arc(arcs.front()).outer.lower(), inside.lower());
    EXPECT_GE(outline.arc(arcs.back()).outer.upper(), inside.upper());
    const Arcs shown(arcs.front(), (std::min)(arcs.back() + 1, arcs.front() + kLattice));
    for (const std::int64_t position : shown)
    {
        const Arc arc = outline.arc(position);
        EXPECT_FALSE(meet(arc.outer, inside).is_empty());
        expect_claims(outline.profile(box), arc);
    }
}

bool repeats(const Outline &outline, std::int64_t shift)
{
    for (std::int64_t position = 0; position < kLattice; ++position)
    {
        const Arc arc = outline.arc(position);
        const Arc next = outline.arc(position + shift);
        const bool same = arc.curvature == next.curvature && arc.monotonicity == next.monotonicity;
        if (!same || arc.open_lower != next.open_lower)
        {
            return false;
        }
    }
    return true;
}

struct Cycle
{
    Operator op;
    std::int64_t quarters;
    Interval period;
};

const std::array kCycles{
    Cycle{Operator::Sin, 4, {2.0 * kPi, 2.0 * kPiUp}},
    Cycle{Operator::Cos, 4, {2.0 * kPi, 2.0 * kPiUp}},
    Cycle{Operator::Tan, 2, {kPi, kPiUp}},
};

struct Row
{
    Operator op;
    Real exponent;
    Interval box;
    std::size_t arcs;
};

struct Reach
{
    Operator op;
    Real exponent;
    Interval box;
    bool defined;
};

const std::array kReaches{
    Reach{Operator::Exp, 0.0, Interval::entire(), true},
    Reach{Operator::Exp, 0.0, Interval::empty(), false},
    Reach{Operator::Log, 0.0, {0.0, 1.0}, false},
    Reach{Operator::Log, 0.0, {kTiny, kInfinity}, true},
    Reach{Operator::Sqrt, 0.0, {0.0, kInfinity}, true},
    Reach{Operator::Sqrt, 0.0, {-kTiny, 1.0}, false},
    Reach{Operator::Sqrt, 0.0, {-2.0, -1.0}, false},
    Reach{Operator::Acos, 0.0, {-1.0, 1.0}, true},
    Reach{Operator::Acos, 0.0, {0.0, shifted(1.0, 1)}, false},
    Reach{Operator::Acosh, 0.0, {1.0, 2.0}, true},
    Reach{Operator::Acosh, 0.0, {shifted(1.0, -1), 2.0}, false},
    Reach{Operator::Atanh, 0.0, {-0.5, 0.5}, true},
    Reach{Operator::Atanh, 0.0, {-1.0, 0.5}, false},
    Reach{Operator::Atanh, 0.0, {-0.5, 1.0}, false},
    Reach{Operator::Entropy, 0.0, {0.0, 1.0}, true},
    Reach{Operator::ConstantPower, 0.0, {-1.0, 1.0}, true},
    Reach{Operator::ConstantPower, 3.0, {-1.0, 1.0}, true},
    Reach{Operator::ConstantPower, 0.5, {0.0, 1.0}, true},
    Reach{Operator::ConstantPower, 0.5, {-1.0, 1.0}, false},
    Reach{Operator::ConstantPower, -0.5, {0.0, 1.0}, false},
    Reach{Operator::ConstantPower, -1.0, {-1.0, 1.0}, false},
    Reach{Operator::ConstantPower, -1.0, {-1.0, 0.0}, false},
    Reach{Operator::ConstantPower, -2.0, {0.0, 1.0}, false},
    Reach{Operator::ConstantPower, -2.0, {-2.0, -1.0}, true},
    Reach{Operator::Sin, 0.0, Interval::entire(), true},
    Reach{Operator::Sin, 0.0, Interval::empty(), false},
    Reach{Operator::Tan, 0.0, {0.0, kHalfPi}, true},
    Reach{Operator::Tan, 0.0, {0.0, kHalfPiUp}, false},
    Reach{Operator::Tan, 0.0, {1.0, 2.0}, false},
    Reach{Operator::Tan, 0.0, {2.0, 4.0}, true},
    Reach{Operator::Tan, 0.0, {0.0, 7.0}, false},
    Reach{Operator::Tan, 0.0, {2.0 * kFar, 2.0 * kFar}, true},
    Reach{Operator::Tan, 0.0, {0.0, 2.0 * kFar}, false},
    Reach{Operator::Tan, 0.0, Interval::empty(), false},
};

const std::array kRows{
    Row{Operator::Exp, 0.0, Interval::entire(), 1},
    Row{Operator::Exp, 0.0, {1.0, 1.0}, 1},
    Row{Operator::Exp, 0.0, Interval::empty(), 0},
    Row{Operator::Exp, 0.0, {kNotNumber, 1.0}, 0},
    Row{Operator::Abs, 0.0, {-1.0, 1.0}, 2},
    Row{Operator::Abs, 0.0, {0.0, 1.0}, 1},
    Row{Operator::Abs, 0.0, {0.0, 0.0}, 1},
    Row{Operator::Log, 0.0, {-1.0, 1.0}, 1},
    Row{Operator::Log, 0.0, {-1.0, 0.0}, 0},
    Row{Operator::Log, 0.0, {0.0, 0.0}, 0},
    Row{Operator::Sqrt, 0.0, {-1.0, 0.0}, 1},
    Row{Operator::Sqrt, 0.0, {-2.0, -1.0}, 0},
    Row{Operator::Entropy, 0.0, {0.0, 0.0}, 1},
    Row{Operator::Entropy, 0.0, {0.3, 0.4}, 2},
    Row{Operator::Atanh, 0.0, {-1.0, 1.0}, 2},
    Row{Operator::Atanh, 0.0, {1.0, 1.0}, 0},
    Row{Operator::Atanh, 0.0, {1.0, 2.0}, 0},
    Row{Operator::Atanh, 0.0, {0.5, 2.0}, 1},
    Row{Operator::ConstantPower, -1.0, {-1.0, 1.0}, 2},
    Row{Operator::ConstantPower, -1.0, {-1.0, 0.0}, 1},
    Row{Operator::ConstantPower, -1.0, {0.0, 1.0}, 1},
    Row{Operator::ConstantPower, -1.0, {0.0, 0.0}, 0},
    Row{Operator::ConstantPower, -0.5, {-1.0, 0.0}, 0},
    Row{Operator::ConstantPower, 0.5, {-1.0, 0.0}, 1},
    Row{Operator::Sin, 0.0, {0.0, 0.0}, 1},
    Row{Operator::Sin, 0.0, {0.0, kHalfPi}, 1},
    Row{Operator::Sin, 0.0, {0.0, kHalfPiUp}, 2},
    Row{Operator::Sin, 0.0, {-1.0, 1.0}, 2},
    Row{Operator::Sin, 0.0, {0.0, 7.0}, 5},
    Row{Operator::Sin, 0.0, Interval::entire(), 0},
    Row{Operator::Sin, 0.0, Interval::empty(), 0},
    Row{Operator::Sin, 0.0, {0.0, 2.0 * kFar}, 0},
    Row{Operator::Tan, 0.0, {1.0, 2.0}, 2},
    Row{Operator::Tan, 0.0, {0.0, kHalfPi}, 1},
};

}

TEST(CurvatureTest, Differences)
{
    Engine engine(kSeed);
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        const Outline outline = outline_of(curve);
        Function function(curve);
        for (const Interval window : windows_of(outline))
        {
            for (const std::int64_t position : outline.arcs(window))
            {
                expect_arc(function, outline.arc(position), window, engine);
            }
        }
    }
}

TEST(CurvatureTest, OpenEnds)
{
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        const Outline outline = outline_of(curve);
        Function function(curve);
        const Interval closure = outline.domain().closure;
        expect_undefined(function, std::nextafter(closure.lower(), -kInfinity));
        expect_undefined(function, std::nextafter(closure.upper(), kInfinity));
        for (const std::int64_t position : outline.arcs(windows_of(outline).front()))
        {
            const Arc arc = outline.arc(position);
            expect_end(function, arc.inner.lower(), arc.open_lower);
            expect_end(function, arc.inner.upper(), arc.open_upper);
        }
    }
}

TEST(CurvatureTest, ArcsMet)
{
    for (const Row &row : kRows)
    {
        SCOPED_TRACE(curve_text({row.op, row.exponent}) + " over " + interval_text(row.box));
        EXPECT_EQ(outline_of(row.op, row.exponent).arcs(row.box).size(), row.arcs);
    }
}

TEST(CurvatureTest, Reaches)
{
    for (const Reach &reach : kReaches)
    {
        SCOPED_TRACE(curve_text({reach.op, reach.exponent}) + " over " + interval_text(reach.box));
        EXPECT_EQ(outline_of(reach.op, reach.exponent).defined(reach.box), reach.defined);
    }
}

TEST(CurvatureTest, ReachesPoints)
{
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        const Outline outline = outline_of(curve);
        Function function(curve);
        for (const Real x : kPlaces)
        {
            const bool finite = std::isfinite(function.at(x));
            EXPECT_EQ(outline.defined(Interval::point(x)), finite) << text(x);
        }
    }
}

TEST(CurvatureTest, ArcsCover)
{
    Engine engine(kSeed);
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        const Outline outline = outline_of(curve);
        for (int k = 0; k < kBoxes; ++k)
        {
            expect_covered(outline, box_of(engine)[0]);
        }
    }
}

TEST(CurvatureTest, ArcsJoin)
{
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        const Outline outline = outline_of(curve);
        const Arcs arcs = outline.arcs(windows_of(outline).front());
        for (std::int64_t position = arcs.front(); position < arcs.back(); ++position)
        {
            const Arc arc = outline.arc(position);
            const Arc next = outline.arc(position + 1);
            EXPECT_EQ(arc.inner.upper(), next.outer.lower());
            EXPECT_EQ(arc.outer.upper(), next.inner.lower());
            EXPECT_LE(arc.inner.upper(), arc.outer.upper());
        }
    }
}

TEST(CurvatureTest, Breaks)
{
    const Outline sine = outline_of(Operator::Sin, 0.0);
    std::vector<std::int64_t> breaks{std::int64_t{1} << 40, (std::int64_t{1} << 51) - 1};
    for (int quarter = -kLattice; quarter <= kLattice; ++quarter)
    {
        breaks.push_back(quarter);
    }
    for (const std::int64_t quarter : breaks)
    {
        SCOPED_TRACE("quarter " + std::to_string(quarter));
        const Interval before = sine.arc(quarter - 1).outer;
        const Interval after = sine.arc(quarter).outer;
        const Real low = after.lower();
        const Real high = before.upper();
        const bool even = quarter % 2 == 0;
        const Real left = even ? std::sin(low) : std::cos(low);
        const Real right = even ? std::sin(high) : std::cos(high);
        EXPECT_LE(left * right, 0.0);
        EXPECT_LE(low, high);
        EXPECT_LE(high, shifted(low, kTightSteps));
    }
}

TEST(CurvatureTest, Period)
{
    for (const Cycle &cycle : kCycles)
    {
        SCOPED_TRACE(curve_text({cycle.op, 0.0}));
        const Outline outline = outline_of(cycle.op, 0.0);
        const Interval period = outline.period().value_or(Interval::empty());
        EXPECT_TRUE(exact(period, cycle.period.lower(), cycle.period.upper()));
        for (std::int64_t shift = 1; shift < cycle.quarters; ++shift)
        {
            EXPECT_FALSE(repeats(outline, shift));
        }
        EXPECT_TRUE(repeats(outline, cycle.quarters));
    }
}

TEST(CurvatureTest, Aperiodic)
{
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        const bool cyclic = std::ranges::find(kCycles, curve.op, &Cycle::op) != kCycles.end();
        EXPECT_EQ(outline_of(curve).period().has_value(), cyclic);
    }
}

TEST(CurvatureTest, OtherOperators)
{
    for (const Operator op : operators())
    {
        if (is_curve(op))
        {
            continue;
        }
        SCOPED_TRACE("operator " + std::to_string(static_cast<int>(op)));
        const Outline outline = outline_of(op, 1.0);
        EXPECT_EQ(outline.arcs(Interval::entire()).size(), 1U);
        EXPECT_EQ(outline.arc(0).curvature, Curvature::Unknown);
        EXPECT_EQ(outline.arc(0).monotonicity, Monotonicity::Unknown);
    }
}
