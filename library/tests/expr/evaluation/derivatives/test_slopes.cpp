#include "bounds.hpp"
#include "core/numbers.hpp"
#include "curves.hpp"
#include "expr/analysis/curvature/bends.hpp"
#include "expr/analysis/curvature/outline.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/evaluation/derivatives/slopes.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "expr/tape/tape.hpp"
#include "random.hpp"
#include "sampling.hpp"
#include "sweep.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <span>

namespace
{

using biyos::Arithmetic;
using biyos::Graph;
using biyos::Interval;
using biyos::meet;
using biyos::Operator;
using biyos::outline_of;
using biyos::Real;
using biyos::slope_over;
using biyos::Tape;
using biyos::test::box_of;
using biyos::test::Curve;
using biyos::test::curve_text;
using biyos::test::curves;
using biyos::test::enclosures;
using biyos::test::Engine;
using biyos::test::exact;
using biyos::test::gradient_of;
using biyos::test::holds;
using biyos::test::interval_text;
using biyos::test::is_curve;
using biyos::test::operator_graph;
using biyos::test::operators;
using biyos::test::Point;
using biyos::test::samples_of;
using biyos::test::text;
using biyos::test::unit;
using biyos::test::within;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNotNumber = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kSmallest = std::numeric_limits<Real>::denorm_min();
constexpr Real kWide = 0x1p-38;
constexpr Real kSteep = 1e100;
constexpr Real kReach = 3.0;
constexpr Real kScaleBelow = 0x1.20dd750429b6cp+0;
constexpr Real kScaleAbove = 0x1.20dd750429b6ep+0;
constexpr int kBoxes = 12;
constexpr int kChords = 200;
constexpr unsigned kSeed = 711;

class Slope
{
  public:
    explicit Slope(const Curve &curve)
        : curve_(curve),
          graph_(operator_graph(curve.op,
                                {.constant = 0.0, .weights = {}, .exponent = curve.exponent})),
          root_(graph_.size() - 1), tape_(graph_, std::span(&root_, 1))
    {
    }

    Interval image(Interval x) const { return enclosures(graph_, std::array{x, x, x}).back(); }

    Interval over(Interval x) const { return slope_over(curve_.op, curve_.exponent, x, image(x)); }

    Real at(Real x) const { return gradient_of(tape_, Point{x}, std::array{1.0})[0]; }

  private:
    Curve curve_;
    Graph graph_;
    biyos::Offset root_;
    Tape tape_;
};

bool is_smooth(const Curve &curve, Interval box)
{
    return outline_of(curve.op, curve.exponent).arcs(box).size() == 1;
}

Interval chord_of(const Slope &slope, Interval box)
{
    const Interval lower = Interval::point(box.lower());
    const Interval upper = Interval::point(box.upper());
    return (slope.image(upper) - slope.image(lower)) / (upper - lower);
}

struct Edge
{
    Curve curve;
    Interval box;
    Interval slope;
};

const std::array kEdges{
    Edge{{Operator::Negation, 0.0}, Interval::entire(), {-1.0, -1.0}},
    Edge{{Operator::Negation, 0.0}, Interval::empty(), Interval::empty()},
    Edge{{Operator::Negation, 0.0}, {kNotNumber, 1.0}, Interval::empty()},
    Edge{{Operator::Abs, 0.0}, {-1.0, 1.0}, {-1.0, 1.0}},
    Edge{{Operator::Abs, 0.0}, {-0.0, -0.0}, {1.0, 1.0}},
    Edge{{Operator::Abs, 0.0}, {-kSmallest, -kSmallest}, {-1.0, -1.0}},
    Edge{{Operator::Exp, 0.0}, Interval::entire(), {0.0, kInfinity}},
    Edge{{Operator::Log, 0.0}, {-1.0, -0.5}, Interval::empty()},
    Edge{{Operator::Sin, 0.0}, Interval::entire(), {-1.0, 1.0}},
    Edge{{Operator::ConstantPower, 0.0}, Interval::entire(), {0.0, 0.0}},
    Edge{{Operator::ConstantPower, 1.0}, {0.0, 0.0}, {1.0, 1.0}},
    Edge{{Operator::ConstantPower, 1.0}, Interval::entire(), {1.0, 1.0}},
    Edge{{Operator::ConstantPower, 2.0}, {-0.0, -0.0}, {0.0, 0.0}},
    Edge{{Operator::ConstantPower, 2.0}, {-kInfinity, 0.0}, {-kInfinity, 0.0}},
    Edge{{Operator::ConstantPower, 3.0}, {-1.0, 0.0}, {0.0, 3.0}},
    Edge{{Operator::SignPower, 1.0}, {-2.0, 2.0}, {1.0, 1.0}},
};

struct Vertical
{
    Curve curve;
    Real end;
};

const std::array kEmptyEnds{
    Vertical{{Operator::Log, 0.0}, 0.0},
    Vertical{{Operator::Sqrt, 0.0}, 0.0},
    Vertical{{Operator::Atanh, 0.0}, 1.0},
    Vertical{{Operator::Entropy, 0.0}, 0.0},
    Vertical{{Operator::ConstantPower, 0.5}, 0.0},
    Vertical{{Operator::ConstantPower, -1.0}, 0.0},
    Vertical{{Operator::SignPower, 0.5}, 0.0},
};

const std::array kSteepEnds{
    Vertical{{Operator::Asin, 0.0}, -1.0},
    Vertical{{Operator::Asin, 0.0}, 1.0},
    Vertical{{Operator::Acos, 0.0}, 1.0},
    Vertical{{Operator::Acosh, 0.0}, 1.0},
};

}

TEST(SlopeTest, HoldsPartials)
{
    Engine engine(kSeed);
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        const Slope slope(curve);
        biyos::test::Function function(curve);
        for (int k = 0; k < kBoxes; ++k)
        {
            const biyos::test::Box box = box_of(engine);
            const Interval found = slope.over(box[0]);
            for (const Point &point : samples_of(box, engine))
            {
                const Real partial = slope.at(point[0]);
                if (std::isfinite(function.at(point[0])) && std::isfinite(partial))
                {
                    EXPECT_TRUE(holds(found, partial, partial))
                        << "at " << text(point[0]) << " in " << interval_text(box[0]);
                }
            }
        }
    }
}

TEST(SlopeTest, HoldsChords)
{
    Engine engine(kSeed);
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        const Slope slope(curve);
        int met = 0;
        for (int k = 0; k < kChords; ++k)
        {
            const Real lower = kReach * (2.0 * unit(engine) - 1.0);
            const Interval box(lower, lower + std::ldexp(1.0, -k % 20));
            if (!is_smooth(curve, box) || chord_of(slope, box).is_empty())
            {
                continue;
            }
            ++met;
            EXPECT_FALSE(meet(chord_of(slope, box), slope.over(box)).is_empty())
                << interval_text(box);
        }
        EXPECT_GT(met, 0);
    }
}

TEST(SlopeTest, NarrowAtPoints)
{
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        const Slope slope(curve);
        int seen = 0;
        for (const Real x : {-2.5, -0.75, -0.3, 0.3, 0.75, 1.25, 2.5})
        {
            const Interval found = slope.over(Interval::point(x));
            if (found.is_empty())
            {
                continue;
            }
            ++seen;
            const Real size = (std::max)(1.0, std::fabs(found.lower()));
            EXPECT_LE(found.upper() - found.lower(), kWide * size) << "at " << text(x);
        }
        EXPECT_GT(seen, 0);
    }
}

TEST(SlopeTest, Edges)
{
    for (const Edge &edge : kEdges)
    {
        SCOPED_TRACE(curve_text(edge.curve) + " over " + interval_text(edge.box));
        const Interval found = Slope(edge.curve).over(edge.box);
        if (edge.slope.is_empty())
        {
            EXPECT_TRUE(found.is_empty()) << interval_text(found);
            continue;
        }
        EXPECT_TRUE(holds(found, edge.slope.lower(), edge.slope.upper()));
        EXPECT_TRUE(within(found, edge.slope.lower() - kWide, edge.slope.upper() + kWide));
    }
}

TEST(SlopeTest, EmptyEnds)
{
    for (const auto &[curve, end] : kEmptyEnds)
    {
        SCOPED_TRACE(curve_text(curve) + " at " + text(end));
        const Interval found = Slope(curve).over(Interval::point(end));
        EXPECT_TRUE(found.is_empty()) << interval_text(found);
    }
}

TEST(SlopeTest, SteepEnds)
{
    for (const auto &[curve, end] : kSteepEnds)
    {
        SCOPED_TRACE(curve_text(curve) + " at " + text(end));
        const Interval found = Slope(curve).over(Interval::point(end));
        EXPECT_FALSE(found.is_empty());
        EXPECT_GT(abs(found).lower(), kSteep) << interval_text(found);
    }
}

TEST(SlopeTest, RoundedScale)
{
    const Real scale = Slope({Operator::Erf, 0.0}).at(0.0);
    EXPECT_TRUE(exact(Arithmetic<Interval>::rounded(scale), kScaleBelow, kScaleAbove));
}

TEST(SlopeTest, OtherOperators)
{
    const Interval box(1.0, 2.0);
    for (const Operator op : operators())
    {
        if (!is_curve(op))
        {
            const Interval found = slope_over(op, 1.0, box, box);
            EXPECT_TRUE(holds(found, -kInfinity, kInfinity)) << static_cast<int>(op);
        }
    }
}
