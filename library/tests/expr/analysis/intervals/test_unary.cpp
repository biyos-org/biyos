#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "curves.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/unary.hpp"
#include "expr/graph/node.hpp"
#include "random.hpp"
#include "sampling.hpp"

#include <gtest/gtest.h>

#include <cmath>

namespace
{

using biyos::image_of;
using biyos::Interval;
using biyos::kInfinity;
using biyos::Operator;
using biyos::Real;
using biyos::test::box_of;
using biyos::test::Curve;
using biyos::test::curve_text;
using biyos::test::curves;
using biyos::test::Engine;
using biyos::test::Function;
using biyos::test::holds;
using biyos::test::interval_text;
using biyos::test::is_curve;
using biyos::test::operators;
using biyos::test::Point;
using biyos::test::samples_of;
using biyos::test::text;

constexpr unsigned kSeed = 712;
constexpr int kBoxes = 12;

}

TEST(IntervalTest, Images)
{
    Engine engine(kSeed);
    for (const Curve &curve : curves())
    {
        SCOPED_TRACE(curve_text(curve));
        Function function(curve);
        for (int k = 0; k < kBoxes; ++k)
        {
            const biyos::test::Box box = box_of(engine);
            const Interval found = image_of(curve.op, Interval::point(curve.exponent), box[0]);
            for (const Point &point : samples_of(box, engine))
            {
                const Real value = function.at(point[0]);
                if (std::isfinite(value))
                {
                    EXPECT_TRUE(holds(found, value, value))
                        << "at " << text(point[0]) << " in " << interval_text(box[0]);
                }
            }
        }
    }
}

TEST(IntervalTest, EmptyImages)
{
    for (const Curve &curve : curves())
    {
        const Interval found =
            image_of(curve.op, Interval::point(curve.exponent), Interval::empty());
        EXPECT_TRUE(found.is_empty()) << curve_text(curve) << " gives " << interval_text(found);
    }
}

TEST(IntervalTest, OtherImages)
{
    for (const Operator op : operators())
    {
        if (!is_curve(op))
        {
            const Interval found = image_of(op, Interval::point(1.0), {1.0, 2.0});
            EXPECT_TRUE(holds(found, -kInfinity, kInfinity)) << static_cast<int>(op);
        }
    }
}
