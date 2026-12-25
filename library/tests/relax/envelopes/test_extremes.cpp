#include "boxes.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "envelopes.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/node.hpp"
#include "margin.hpp"
#include "random.hpp"
#include "relax/envelopes/extremes.hpp"
#include "relax/envelopes/row.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace
{

using biyos::Interval;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::Operator;
using biyos::Real;
using biyos::relax::Row;
using biyos::test::admits;
using biyos::test::Box;
using biyos::test::draw_box;
using biyos::test::draw_from;
using biyos::test::edge_boxes;
using biyos::test::Engine;
using biyos::test::envelope_of;
using biyos::test::is_free;
using biyos::test::kScales;
using biyos::test::margin_sign;
using biyos::test::pick;
using biyos::test::probes_of;
using biyos::test::scaled;
using biyos::test::unit;

constexpr unsigned kSeed = 733;
constexpr int kBoxes = 2000;
constexpr int kDraws = 40;
constexpr std::size_t kWidest = 4;
constexpr Real kSlack = 32 * kEpsilon;

using Point = std::vector<Real>;
using Corners = std::array<Real, 4>;

struct Rows
{
    std::vector<Real> storage;
    std::array<Row<>, 2> chords;
    std::vector<Row<1>> supports;
};

struct Place
{
    Real across;
    Real along;
};

Row<> stale_row(std::span<Real> coefficients)
{
    return {.coefficients = coefficients, .lower = 0.0, .upper = 0.0};
}

Rows stale_rows(std::size_t children)
{
    Rows rows{
        .storage = std::vector<Real>(2 * children, 1.0),
        .chords = {},
        .supports = std::vector<Row<1>>(children,
                                        Row<1>{.coefficients = {1.0}, .lower = 0.0, .upper = 0.0}),
    };
    const std::span<Real> storage(rows.storage);
    rows.chords = {stale_row(storage.first(children)), stale_row(storage.last(children))};
    return rows;
}

Rows max_rows(const Box &children)
{
    Rows rows = stale_rows(children.size());
    biyos::relax::max_below(children, rows.supports);
    biyos::relax::max_above(children, rows.chords);
    return rows;
}

Rows min_rows(const Box &children)
{
    Rows rows = stale_rows(children.size());
    biyos::relax::min_below(children, rows.chords);
    biyos::relax::min_above(children, rows.supports);
    return rows;
}

Point scaled_point(Point at, Real scale)
{
    std::ranges::for_each(at, [scale](Real &x) { x *= scale; });
    return at;
}

bool holds(const Rows &rows, Real value, const Point &at, Real lift)
{
    const Point point = scaled_point(at, lift);
    bool inside = true;
    for (std::size_t k = 0; k < at.size(); ++k)
    {
        const Row<1> support = scaled(rows.supports[k], lift);
        inside = inside && admits(support, {lift * value, 1.0}, {point[k]});
    }
    for (const Row<> &chord : rows.chords)
    {
        inside = inside && admits(scaled(chord, lift), {lift * value, 1.0}, point);
    }
    return inside;
}

bool all_free(const Rows &rows)
{
    return std::ranges::all_of(rows.supports, is_free<1>) &&
           std::ranges::all_of(rows.chords, is_free<std::dynamic_extent>);
}

void expect_holds(const Box &children, const Point &at, Real lift = 1.0)
{
    EXPECT_TRUE(holds(max_rows(children), (std::ranges::max)(at), at, lift))
        << "max at " << testing::PrintToString(at);
    EXPECT_TRUE(holds(min_rows(children), (std::ranges::min)(at), at, lift))
        << "min at " << testing::PrintToString(at);
}

Real largest_of(const Box &children)
{
    Real largest = 0.0;
    for (const Interval child : children)
    {
        largest = (std::max)({largest, std::fabs(child.lower()), std::fabs(child.upper())});
    }
    return largest;
}

bool touches(const Row<> &row, const Point &at, Real largest)
{
    return !is_free(row) &&
           margin_sign(row, {(std::ranges::max)(at), 1.0}, at, {kSlack, largest}) <= 0;
}

Point corner_of(const Box &children, Engine &engine)
{
    Point corner;
    for (const Interval child : children)
    {
        corner.push_back(pick(engine, 2) == 0 ? child.lower() : child.upper());
    }
    return corner;
}

Real first_split(const Corners &heights, Place at)
{
    const auto [origin, right, left, far] = heights;
    return at.across >= at.along ? origin + at.across * (right - origin) + at.along * (far - right)
                                 : origin + at.along * (left - origin) + at.across * (far - left);
}

Real second_split(const Corners &heights, Place at)
{
    const auto [origin, right, left, far] = heights;
    return at.across + at.along <= 1.0
               ? origin + at.across * (right - origin) + at.along * (left - origin)
               : far + (1.0 - at.across) * (left - far) + (1.0 - at.along) * (right - far);
}

Real hull_above(const Corners &heights, Place at)
{
    return (std::max)(first_split(heights, at), second_split(heights, at));
}

Real sum_of(const Row<> &row, const Point &at)
{
    return row.coefficients[0] * at[0] + row.coefficients[1] * at[1];
}

Real ceiling_at(const Rows &rows, const Point &at)
{
    const auto &[first, second] = rows.chords;
    return (std::min)(first.upper - sum_of(first, at), second.upper - sum_of(second, at));
}

Real floor_at(const Rows &rows, const Point &at)
{
    const auto &[first, second] = rows.chords;
    return (std::max)(first.lower - sum_of(first, at), second.lower - sum_of(second, at));
}

Corners corners_of(Interval x, Interval y, Real (*value)(Real, Real))
{
    return {value(x.lower(), y.lower()),
            value(x.upper(), y.lower()),
            value(x.lower(), y.upper()),
            value(x.upper(), y.upper())};
}

Real larger(Real x, Real y)
{
    return (std::max)(x, y);
}

Real minus_smaller(Real x, Real y)
{
    return -(std::min)(x, y);
}

}

TEST(EnvelopeTest, ExtremesCutNoPoint)
{
    Engine engine(kSeed);
    for (int k = 0; k < kBoxes; ++k)
    {
        Box children(1 + pick(engine, kWidest), Interval::empty());
        std::ranges::generate(children, [&engine] { return draw_box(engine); });
        for (int draw = 0; draw < kDraws; ++draw)
        {
            expect_holds(children, corner_of(children, engine));
            expect_holds(children, draw_from(children, engine));
        }
    }
}

TEST(EnvelopeTest, ExtremesEdges)
{
    for (const auto [size, lift] : kScales)
    {
        for (const Interval x : edge_boxes(size))
        {
            for (const Interval y : edge_boxes(size))
            {
                for (const Real first : probes_of(x, size))
                {
                    for (const Real second : probes_of(y, size))
                    {
                        expect_holds({x, y}, {first, second}, lift);
                    }
                }
            }
        }
    }
}

TEST(EnvelopeTest, ExtremesEmpty)
{
    for (const Interval empty :
         {Interval::empty(), Interval(std::nan(""), 1.0), Interval(2.0, 1.0)})
    {
        for (const Interval other : edge_boxes(1.0))
        {
            for (const Box &children : {Box{empty, other}, Box{other, empty}, Box{empty}})
            {
                EXPECT_TRUE(all_free(max_rows(children)));
                EXPECT_TRUE(all_free(min_rows(children)));
            }
        }
    }
}

TEST(EnvelopeTest, ExtremesHull)
{
    Engine engine(kSeed);
    for (int k = 0; k < kBoxes; ++k)
    {
        const Box box{draw_box(engine), draw_box(engine)};
        const Corners high = corners_of(box[0], box[1], larger);
        const Corners low = corners_of(box[0], box[1], minus_smaller);
        const Real slack = kSlack * largest_of(box);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Place at{unit(engine), unit(engine)};
            const Point point{std::lerp(box[0].lower(), box[0].upper(), at.across),
                              std::lerp(box[1].lower(), box[1].upper(), at.along)};
            EXPECT_NEAR(ceiling_at(max_rows(box), point), hull_above(high, at), slack);
            EXPECT_NEAR(floor_at(min_rows(box), point), -hull_above(low, at), slack);
        }
    }
}

TEST(EnvelopeTest, MaxFacets)
{
    const Rows rows = max_rows({{0.0, 2.0}, {1.0, 3.0}});
    const Point low{0.0, 1.0};
    const Point right{2.0, 1.0};
    const Point left{0.0, 3.0};
    const Point high{2.0, 3.0};
    for (const Point &corner : {low, right, left})
    {
        EXPECT_TRUE(touches(rows.chords[0], corner, 3.0)) << testing::PrintToString(corner);
    }
    for (const Point &corner : {right, left, high})
    {
        EXPECT_TRUE(touches(rows.chords[1], corner, 3.0)) << testing::PrintToString(corner);
    }
}

TEST(EnvelopeTest, MaxInfiniteEnd)
{
    const Interval x(0.0, 2.0);
    const Interval y(1.0, 3.0);
    const Rows open = max_rows({x, y, {0.0, kInfinity}});
    EXPECT_TRUE(std::ranges::none_of(open.supports, is_free<1>));
    EXPECT_TRUE(touches(open.chords[0], {0.0, 1.0, 0.0}, 3.0));
    EXPECT_TRUE(touches(open.chords[0], {2.0, 1.0, 0.0}, 3.0));
    EXPECT_TRUE(touches(open.chords[0], {0.0, 3.0, 0.0}, 3.0));
    EXPECT_TRUE(touches(open.chords[1], {2.0, 3.0, 0.0}, 3.0));
    const Rows under = max_rows({x, y, {-kInfinity, 1.0}});
    EXPECT_TRUE(touches(under.chords[0], {0.0, 1.0, 1.0}, 3.0));
    EXPECT_TRUE(touches(under.chords[1], {2.0, 3.0, 1.0}, 3.0));
    const Rows down = max_rows({{-kInfinity, 2.0}, y});
    EXPECT_TRUE(touches(down.chords[0], {2.0, 1.0}, 3.0));
    EXPECT_TRUE(touches(down.chords[1], {2.0, 1.0}, 3.0));
    EXPECT_TRUE(touches(down.chords[1], {-1e6, 3.0}, 3.0));
}

TEST(EnvelopeTest, MaxRay)
{
    const Box box{{0.0, 1.0}, {0.0, kInfinity}};
    const Rows rows = max_rows(box);
    ASSERT_TRUE(std::ranges::none_of(rows.chords, is_free<std::dynamic_extent>));
    for (const Real x : {0.0, 0.25, 1.0})
    {
        for (const Real y : {0.0, 2.0, 1024.0})
        {
            EXPECT_EQ(margin_sign(rows.chords[0], {x + y, 1.0}, Point{x, y}), 0);
            EXPECT_EQ(margin_sign(rows.chords[1], {y + 1.0, 1.0}, Point{x, y}), 0);
            expect_holds(box, {x, y});
        }
    }
}

TEST(EnvelopeTest, MaxRays)
{
    const Interval ray(-2.0, kInfinity);
    const Rows two = max_rows({ray, {1.0, kInfinity}});
    ASSERT_FALSE(is_free(two.chords[0]));
    EXPECT_TRUE(is_free(two.chords[1]));
    for (const Point &at : {Point{-2.0, 1.0}, Point{0.0, 1.0}, Point{-2.0, 64.0}})
    {
        EXPECT_EQ(margin_sign(two.chords[0], {at[0] + at[1] + 2.0, 1.0}, at), 0);
    }
    const Rows both = max_rows({ray, Interval::entire()});
    EXPECT_TRUE(std::ranges::all_of(both.chords, is_free<std::dynamic_extent>));
}

TEST(EnvelopeTest, MinRay)
{
    const Rows rows = min_rows({{-1.0, 0.0}, {-kInfinity, 0.0}});
    ASSERT_TRUE(std::ranges::none_of(rows.chords, is_free<std::dynamic_extent>));
    for (const Point &at : {Point{0.0, 0.0}, Point{-1.0, 0.0}, Point{0.0, -64.0}})
    {
        EXPECT_EQ(margin_sign(rows.chords[0], {at[0] + at[1], 1.0}, at), 0);
    }
}

TEST(EnvelopeTest, MaxEquality)
{
    const Rows rows = max_rows({{2.0, 3.0}, {0.0, 1.0}});
    EXPECT_FALSE(is_free(rows.supports[0]));
    EXPECT_TRUE(is_free(rows.supports[1]));
    EXPECT_TRUE(is_free(rows.chords[1]));
    for (const Real x : {2.0, 2.25, 3.0})
    {
        for (const Real y : {0.0, 1.0})
        {
            EXPECT_EQ(margin_sign(rows.supports[0], {x, 1.0}, {x}), 0);
            EXPECT_EQ(margin_sign(rows.chords[0], {x, 1.0}, Point{x, y}), 0);
        }
    }
}

TEST(EnvelopeTest, MaxAbs)
{
    Engine engine(kSeed);
    for (int k = 0; k < kBoxes; ++k)
    {
        const Interval box = draw_box(engine);
        const Rows rows = max_rows({box, -box});
        const auto envelope = envelope_of({.op = Operator::Abs, .exponent = 0.0}, box);
        const Row<1> &chord = envelope.above[0];
        const Real slack = kSlack * largest_of({box});
        for (const Real x : {box.lower(), box.upper(), std::lerp(box.lower(), box.upper(), 0.3)})
        {
            EXPECT_NEAR(ceiling_at(rows, {x, -x}), chord.upper - chord.coefficients[0] * x, slack);
        }
    }
}
