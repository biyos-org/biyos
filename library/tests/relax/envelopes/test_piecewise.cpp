#include "boxes.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/zero.hpp"
#include "exact.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/points.hpp"
#include "margin.hpp"
#include "random.hpp"
#include "relax/envelopes/piecewise.hpp"
#include "relax/envelopes/row.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <span>
#include <vector>

namespace
{

using biyos::bounded;
using biyos::identical;
using biyos::Interval;
using biyos::is_zero;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::PiecewiseLinear;
using biyos::Real;
using biyos::relax::most_edges;
using biyos::relax::piecewise_above;
using biyos::relax::piecewise_below;
using biyos::relax::Row;
using biyos::test::draw_from;
using biyos::test::edge_boxes;
using biyos::test::Engine;
using biyos::test::Exact;
using biyos::test::is_free;
using biyos::test::kCap;
using biyos::test::kScales;
using biyos::test::pick;
using biyos::test::probes_of;
using biyos::test::scaled;
using biyos::test::unit;

constexpr unsigned kSeed = 739;
constexpr int kLines = 3000;
constexpr int kDraws = 8;
constexpr std::size_t kMostPoints = 9;
constexpr std::size_t kSpare = 4;
constexpr Real kReach = 8.0;
constexpr Real kSlack = 256 * kEpsilon;
constexpr Real kFew = 8 * kEpsilon;

using Values = std::vector<Real>;

struct Breakpoints
{
    Values x;
    Values y;

    PiecewiseLinear view() const { return {.x = x, .y = y}; }
};

struct Hulls
{
    std::vector<Row<1>> below;
    std::vector<Row<1>> above;
};

struct Vertex
{
    Real x;
    Real y;
};

const Breakpoints kTent{.x = {0.0, 1.0, 2.0}, .y = {0.0, 1.0, 0.0}};
const Breakpoints kAbs{.x = {-1.0, 0.0, 1.0}, .y = {1.0, 0.0, 1.0}};

std::vector<Row<1>> taken(std::span<const Row<1>> room, std::size_t written)
{
    const std::span<const Row<1>> rows = room.first(written);
    EXPECT_TRUE(std::ranges::none_of(rows, is_free<1>));
    EXPECT_TRUE(std::ranges::all_of(room.subspan(written), is_free<1>));
    return {rows.begin(), rows.end()};
}

Hulls hulls_of(const Breakpoints &line, Interval box)
{
    const std::size_t most = most_edges(line.view(), box);
    std::vector<Row<1>> rows(most + kSpare, {.coefficients = {1.0}, .lower = 0.0, .upper = 0.0});
    const std::span<Row<1>> room(rows);
    const std::size_t below = piecewise_below(line.view(), box, room);
    const std::vector<Row<1>> floor = taken(room, below);
    const std::size_t above = piecewise_above(line.view(), box, room.subspan(below));
    EXPECT_LE(below + above, most);
    return {.below = floor, .above = taken(room.subspan(below), above)};
}

std::size_t segment_at(const Breakpoints &line, Real x)
{
    std::size_t segment = 0;
    while (segment + 2 < line.x.size() && x > line.x[segment + 1])
    {
        ++segment;
    }
    return segment;
}

Exact difference(Real left, Real right)
{
    Exact result(left);
    result += Exact(-right);
    return result;
}

Exact scaled_value(const Breakpoints &line, std::size_t segment, Real x)
{
    const Exact width = difference(line.x[segment + 1], line.x[segment]);
    const Exact rise = difference(line.y[segment + 1], line.y[segment]);
    Exact value = Exact(line.y[segment]) * width;
    value += rise * difference(x, line.x[segment]);
    return value;
}

int side_sign(const Breakpoints &line, const Row<1> &row, Real side, Real x)
{
    const std::size_t segment = segment_at(line, x);
    const Exact width = difference(line.x[segment + 1], line.x[segment]);
    Exact rest = Exact(row.coefficients[0]) * Exact(x);
    rest += Exact(-side);
    Exact margin = scaled_value(line, segment, x);
    margin += rest * width;
    return margin.sign();
}

bool holds(const Breakpoints &line, const Row<1> &row, Real x)
{
    return (!bounded(row.lower) || side_sign(line, row, row.lower, x) >= 0) &&
           (!bounded(row.upper) || side_sign(line, row, row.upper, x) <= 0);
}

bool all_hold(const Breakpoints &line, const std::vector<Row<1>> &rows, Real x)
{
    const auto met = [&line, x](const Row<1> &row) { return holds(line, row, x); };
    return std::ranges::all_of(rows, met);
}

Breakpoints lifted(Breakpoints line, Real lift)
{
    std::ranges::for_each(line.x, [lift](Real &x) { x *= lift; });
    std::ranges::for_each(line.y, [lift](Real &y) { y *= lift; });
    return line;
}

Values around(Real x, Interval box)
{
    Values places;
    for (const Real place : {std::nextafter(x, -kInfinity), x, std::nextafter(x, kInfinity)})
    {
        places.push_back(std::clamp(place, box.lower(), box.upper()));
    }
    return places;
}

Values places_in(const Breakpoints &line, Interval box, Real size)
{
    Values places = probes_of(box, size);
    if (box.is_empty())
    {
        return places;
    }
    for (const Real x : line.x)
    {
        std::ranges::copy(around(x, box), std::back_inserter(places));
    }
    return places;
}

void expect_holds(const Breakpoints &line, Interval box, Real size, Real lift)
{
    const Hulls hulls = hulls_of(line, box);
    const Breakpoints high = lifted(line, lift);
    for (const Real x : places_in(line, box, size))
    {
        for (const std::vector<Row<1>> &rows : {hulls.below, hulls.above})
        {
            for (const Row<1> &row : rows)
            {
                EXPECT_TRUE(holds(high, scaled(row, lift), lift * x))
                    << row.lower << " <= w + " << row.coefficients[0] << " x <= " << row.upper
                    << " cuts x = " << x << " in [" << box.lower() << ", " << box.upper() << "]";
            }
        }
    }
}

Breakpoints draw_breakpoints(Engine &engine, Real step)
{
    Breakpoints line;
    Real x = -kReach / 2;
    const std::size_t points = 2 + pick(engine, kMostPoints - 1);
    for (std::size_t k = 0; k < points; ++k)
    {
        x += step * static_cast<Real>(1 + pick(engine, 8));
        line.x.push_back(x);
        line.y.push_back(static_cast<Real>(pick(engine, 9)) / 2 - 2);
    }
    return line;
}

Interval draw_side(const Breakpoints &line, Engine &engine)
{
    const auto draw = [&line, &engine]
    {
        return pick(engine, 3) == 0 ? line.x[pick(engine, line.x.size())]
                                    : kReach * (2 * unit(engine) - 1);
    };
    const Real first = draw();
    const Real last = draw();
    return {(std::min)(first, last), (std::max)(first, last)};
}

Interval draw_box(const Breakpoints &line, Engine &engine)
{
    const Interval box = draw_side(line, engine);
    const std::size_t kind = pick(engine, 8);
    return {kind == 0 || kind == 1 ? -kInfinity : box.lower(),
            kind == 1 || kind == 2 ? kInfinity : box.upper()};
}

Real value_at(const Breakpoints &line, Real x)
{
    const std::size_t segment = segment_at(line, x);
    const Real ratio = (x - line.x[segment]) / (line.x[segment + 1] - line.x[segment]);
    return line.y[segment] + ratio * (line.y[segment + 1] - line.y[segment]);
}

Real end_slope(const Breakpoints &line, std::size_t segment)
{
    return (line.y[segment + 1] - line.y[segment]) / (line.x[segment + 1] - line.x[segment]);
}

std::vector<Vertex> vertices_of(const Breakpoints &line, Interval box)
{
    std::vector<Vertex> vertices;
    for (const Real end : {box.lower(), box.upper()})
    {
        if (bounded(end))
        {
            vertices.push_back({end, value_at(line, end)});
        }
    }
    for (std::size_t k = 0; k < line.x.size(); ++k)
    {
        if (box.lower() < line.x[k] && line.x[k] < box.upper())
        {
            vertices.push_back({line.x[k], line.y[k]});
        }
    }
    return vertices;
}

Real chord_at(Vertex from, Vertex to, Real x)
{
    const Real ratio = to.x > from.x ? (x - from.x) / (to.x - from.x) : 0.0;
    return from.y + ratio * (to.y - from.y);
}

Real least_ray(const Breakpoints &line, Interval box, Vertex from, Real x)
{
    Real least = kInfinity;
    if (!bounded(box.upper()) && from.x <= x)
    {
        least = from.y + end_slope(line, line.x.size() - 2) * (x - from.x);
    }
    if (!bounded(box.lower()) && x <= from.x)
    {
        least = (std::min)(least, from.y + end_slope(line, 0) * (x - from.x));
    }
    return least;
}

Real hull_below(const Breakpoints &line, Interval box, Real x)
{
    Real least = kInfinity;
    const std::vector<Vertex> vertices = vertices_of(line, box);
    for (const Vertex from : vertices)
    {
        least = (std::min)(least, least_ray(line, box, from, x));
        for (const Vertex to : vertices)
        {
            if (from.x <= x && x <= to.x)
            {
                least = (std::min)(least, chord_at(from, to, x));
            }
        }
    }
    return least;
}

Breakpoints mirrored(Breakpoints line)
{
    std::ranges::for_each(line.y, [](Real &y) { y = -y; });
    return line;
}

bool has_floor(const Breakpoints &line, Interval box)
{
    if (bounded(box.lower()) || bounded(box.upper()))
    {
        return true;
    }
    const Real first = end_slope(line, 0);
    const Real last = end_slope(line, line.x.size() - 2);
    return first < last || (is_zero(first) && is_zero(last));
}

Real floor_at(const std::vector<Row<1>> &rows, Real x)
{
    Real highest = -kInfinity;
    for (const Row<1> &row : rows)
    {
        highest = (std::max)(highest, row.lower - row.coefficients[0] * x);
    }
    return highest;
}

Real ceiling_at(const std::vector<Row<1>> &rows, Real x)
{
    Real lowest = kInfinity;
    for (const Row<1> &row : rows)
    {
        lowest = (std::min)(lowest, row.upper - row.coefficients[0] * x);
    }
    return lowest;
}

void expect_tight(const Breakpoints &line, Interval box, Real x)
{
    const Hulls hulls = hulls_of(line, box);
    const Breakpoints mirror = mirrored(line);
    const Real slack = kSlack * kReach * kReach;
    if (has_floor(line, box))
    {
        EXPECT_NEAR(floor_at(hulls.below, x), hull_below(line, box, x), slack);
    }
    else
    {
        EXPECT_TRUE(hulls.below.empty());
    }
    if (has_floor(mirror, box))
    {
        EXPECT_NEAR(ceiling_at(hulls.above, x), -hull_below(mirror, box, x), slack);
    }
    else
    {
        EXPECT_TRUE(hulls.above.empty());
    }
}

void expect_touch(const Breakpoints &line, Interval box, std::size_t vertex)
{
    const Real x = line.x[vertex];
    const Real y = line.y[vertex];
    const Real tallest = *std::ranges::max_element(line.y);
    EXPECT_NEAR(floor_at(hulls_of(line, box).below, x), y, kFew) << "tallest " << tallest;
    EXPECT_NEAR(ceiling_at(hulls_of(mirrored(line), box).above, x), -y, kFew)
        << "tallest " << tallest;
}

}

TEST(EnvelopeTest, PiecewiseTent)
{
    struct Case
    {
        Interval box;
        std::size_t most;
        std::size_t below;
        std::size_t above;
    };
    const std::vector<Case> cases{
        {.box = {0.5, 2.0}, .most = 3, .below = 1, .above = 2},
        {.box = {0.0, 1.0}, .most = 2, .below = 1, .above = 1},
        {.box = {3.0, 4.0}, .most = 2, .below = 1, .above = 1},
        {.box = {1.0, 1.0}, .most = 2, .below = 1, .above = 1},
        {.box = {0.2, 0.7}, .most = 2, .below = 1, .above = 1},
        {.box = {0.5, kInfinity}, .most = 4, .below = 1, .above = 2},
        {.box = {-kInfinity, 0.5}, .most = 3, .below = 1, .above = 1},
        {.box = Interval::entire(), .most = 5, .below = 0, .above = 2},
        {.box = Interval::empty(), .most = 2, .below = 0, .above = 0},
    };
    for (const auto &[box, most, below, above] : cases)
    {
        EXPECT_EQ(most_edges(kTent.view(), box), most) << box.lower() << ", " << box.upper();
        const Hulls hulls = hulls_of(kTent, box);
        EXPECT_EQ(hulls.below.size(), below) << box.lower() << ", " << box.upper();
        EXPECT_EQ(hulls.above.size(), above) << box.lower() << ", " << box.upper();
        for (const Real x : probes_of(box, 1.0))
        {
            if (std::fabs(x) <= kReach)
            {
                expect_tight(kTent, box, x);
            }
        }
    }
}

TEST(EnvelopeTest, PiecewiseHull)
{
    Engine engine(kSeed);
    for (int k = 0; k < kLines; ++k)
    {
        const Breakpoints line = draw_breakpoints(engine, 0.125);
        const Interval box = draw_box(line, engine);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const Interval near = meet(box, {-kReach, kReach});
            expect_tight(line, box, std::lerp(near.lower(), near.upper(), unit(engine)));
        }
    }
}

TEST(EnvelopeTest, PiecewiseCutsNoPoint)
{
    Engine engine(kSeed);
    for (int k = 0; k < kLines; ++k)
    {
        const Breakpoints line = draw_breakpoints(engine, 1.0 / 3);
        const Interval box = draw_box(line, engine);
        expect_holds(line, box, 1.0, 1.0);
        expect_holds(line, Interval::point(draw_from(box, engine)), 1.0, 1.0);
    }
}

TEST(EnvelopeTest, PiecewiseStraight)
{
    Engine engine(kSeed);
    for (int k = 0; k < kLines; ++k)
    {
        Breakpoints line = draw_breakpoints(engine, 1.0 / 7);
        std::ranges::transform(line.x, line.y.begin(), [](Real x) { return x / 3; });
        expect_holds(line, {line.x.front(), line.x.back()}, 1.0, 1.0);
        expect_holds(line, draw_box(line, engine), 1.0, 1.0);
    }
}

TEST(EnvelopeTest, PiecewiseEdges)
{
    for (const auto [size, lift] : kScales)
    {
        for (Breakpoints line : {kTent, kAbs, mirrored(kTent), Breakpoints{{0.0, 3.0}, {0.0, 1.0}}})
        {
            std::ranges::for_each(line.x, [size](Real &x) { x *= size; });
            std::ranges::for_each(line.y, [size](Real &y) { y *= size; });
            for (const Interval box : edge_boxes(size))
            {
                expect_holds(line, box, size, lift);
            }
        }
    }
}

TEST(EnvelopeTest, PiecewiseInfiniteSide)
{
    const Hulls right = hulls_of(kAbs, {-1.0, kInfinity});
    ASSERT_EQ(right.below.size(), 2);
    EXPECT_NEAR(right.below[0].coefficients[0], 1.0, kSlack);
    EXPECT_NEAR(right.below[1].coefficients[0], -1.0, kSlack);
    EXPECT_GE(right.below[1].coefficients[0], -1.0);
    ASSERT_EQ(right.above.size(), 1);
    EXPECT_LE(right.above[0].coefficients[0], -1.0);
}

TEST(EnvelopeTest, PiecewiseSpike)
{
    const Breakpoints small{.x = {0.0, 1.0, 2.0, 3.0, 4.0, 5.0},
                            .y = {0.0, 0.1, 10.0, 0.1 * 3, 0.1 * 4, 0.1 * 5}};
    const Breakpoints tall{.x = {0.0, 2.0, 4.0, 5.0, 6.0, 9.0},
                           .y = {-3.0, 2.0, -3.0, 0x1.8p55, -2.0, 4.0}};
    for (const Breakpoints &line : {small, tall, mirrored(small), mirrored(tall)})
    {
        const Interval box(-kInfinity, line.x.back());
        const Hulls hulls = hulls_of(line, box);
        for (const Real x : {-1e6, -100.0, -1.0, box.upper()})
        {
            EXPECT_TRUE(all_hold(line, hulls.below, x)) << "x = " << x;
            EXPECT_TRUE(all_hold(line, hulls.above, x)) << "x = " << x;
        }
    }
}

TEST(EnvelopeTest, PiecewiseTall)
{
    for (const Real tall : {1e6, 1e10, 1e14, 1e16, 1e300})
    {
        for (const Real first : {2.0, 2.1})
        {
            const Breakpoints line{.x = {0.0, 1.0, 4.0, 5.0}, .y = {first, tall, 1.0, -1.0}};
            expect_touch(line, {0.0, 5.0}, 0);
            expect_touch(line, {0.0, 5.0}, 3);
        }
    }
}

TEST(EnvelopeTest, PiecewiseUlp)
{
    const Interval box(-1.0, std::nextafter(0.25, 1.0));
    for (const Real tall : {1e9, 1e10, 1e12, 1e14, 1e16})
    {
        expect_touch({.x = {-1.0, 0.25, 1.0}, .y = {tall, 0.0, 1.0}}, box, 1);
    }
}

TEST(EnvelopeTest, PiecewiseRay)
{
    const Interval box(-kInfinity, 5.0);
    const Breakpoints line{.x = {0.0, 1.0, 2.0, 3.0, 5.0}, .y = {-1.0, -1.0, 1e16, 0.1, 0.0}};
    expect_touch(line, box, 1);
    expect_touch(line, box, 4);
}

TEST(EnvelopeTest, PiecewisePoint)
{
    const Breakpoints line{.x = {0.0, 1.0}, .y = {0.0, 1e10}};
    const Hulls hulls = hulls_of(line, Interval::point(0.5));
    ASSERT_EQ(hulls.below.size(), 1);
    ASSERT_EQ(hulls.above.size(), 1);
    EXPECT_TRUE(is_zero(hulls.below[0].coefficients[0]));
    EXPECT_TRUE(is_zero(hulls.above[0].coefficients[0]));
}

TEST(EnvelopeTest, PiecewiseFlatEnds)
{
    const Breakpoints step{.x = {-1.0, 0.0, 1.0, 2.0}, .y = {0.0, 0.0, 1.0, 1.0}};
    const Hulls hulls = hulls_of(step, Interval::entire());
    ASSERT_EQ(hulls.below.size(), 1);
    ASSERT_EQ(hulls.above.size(), 1);
    EXPECT_TRUE(is_zero(hulls.below[0].coefficients[0]));
    EXPECT_TRUE(is_zero(hulls.below[0].lower));
    EXPECT_TRUE(is_zero(hulls.above[0].coefficients[0]));
    EXPECT_TRUE(identical(hulls.above[0].upper, 1.0));
}

TEST(EnvelopeTest, PiecewiseSteep)
{
    const Breakpoints kink{.x = {0.0, 1.0, 2.0}, .y = {0.0, -kCap, 2 * kCap}};
    const Hulls hulls = hulls_of(kink, {0.0, 2.0});
    ASSERT_EQ(hulls.below.size(), 1);
    EXPECT_NEAR(hulls.below[0].coefficients[0], kCap, 1.0);
    expect_holds(kink, {0.0, 2.0}, 1.0, 1.0);
}

TEST(EnvelopeTest, PiecewiseNarrow)
{
    const Breakpoints line{.x = {0.0, 1.0, 3.0}, .y = {0.0, 1.0 / 3, -5.0}};
    const Real next = std::nextafter(0.5, 1.0);
    const Hulls hulls = hulls_of(line, {0.5, next});
    ASSERT_EQ(hulls.below.size(), 1);
    ASSERT_EQ(hulls.above.size(), 1);
    EXPECT_NEAR(hulls.below[0].coefficients[0], -1.0 / 3, kSlack);
    EXPECT_NEAR(hulls.above[0].coefficients[0], -1.0 / 3, kSlack);
}
