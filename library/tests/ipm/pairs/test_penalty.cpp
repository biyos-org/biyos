#include "core/env/env.hpp"
#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/pair.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/relaxation.hpp"
#include "ipm/pairs/penalty.hpp"
#include "linalg/sparse/pattern.hpp"
#include "quadratic.hpp"
#include "shaped.hpp"
#include "spans.hpp"
#include "standing.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Offset;
using biyos::Real;
using biyos::text_of;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::ipm::Bounds;
using biyos::ipm::Dynamic;
using biyos::ipm::Extent;
using biyos::ipm::Pair;
using biyos::ipm::Penalty;
using biyos::ipm::Problem;
using biyos::ipm::relaxed_lower;
using biyos::ipm::relaxed_upper;
using biyos::ipm::Standing;
using biyos::test::Bound;
using biyos::test::expect_same;
using biyos::test::kStanding;
using biyos::test::Quadratic;
using biyos::test::Row;
using biyos::test::Shaped;
using biyos::test::spans;
using biyos::test::Spans;
using biyos::test::Structure;

using Pairs = std::vector<Pair>;
using Point = std::vector<Real>;
using Standings = std::vector<Standing>;

constexpr Real kLower = -3.0;
constexpr Real kUpper = 5.0;
constexpr Real kWeight = 2.5;
constexpr Real kStep = 1e-3;
constexpr Real kNear = 1e-9;
constexpr Real kStale = 99.0;
constexpr std::array<Real, 4> kLevel{};
constexpr Standing kSmall{.mu = 1e-3, .slopes = kLevel};
constexpr Standing kUnit{.mu = 1.0, .slopes = kLevel};
constexpr Standing kRefused{.mu = 1.0, .slopes = kLevel, .refused = true};
constexpr Band kTight{.absolute = 0.0, .relative = 0.0};
constexpr Band kWide{.absolute = 0.5, .relative = 0.0};
constexpr Pair kFirst{.p = {.variable = 0, .sign = 1.0, .bound = kLower},
                      .q = {.variable = 2, .sign = 1.0, .bound = 0.0}};
constexpr Pair kQuadrant{.p = {.variable = 0}, .q = {.variable = 1}};

constexpr Pair kMixed{.p = {.variable = 0, .sign = 1.0, .bound = kLower},
                      .q = {.variable = 1, .sign = -1.0, .bound = kUpper}};
constexpr std::array<Real, 3> kMovedLower{kLower - 0.25, kLower, -kInfinity};
constexpr std::array<Real, 3> kMovedUpper{kUpper, kUpper + 0.125, kInfinity};

const Point kInside{1.0, 1.0};
const Standings kHeld(4, kRefused);
const std::vector<Real> kCurved{2.0, 1.0, 0.5, 1.0, 4.0, 0.0, 0.5, 0.0, 6.0};
const std::vector<Real> kRow{1.0, 0.0, 0.0, 0.0, 0.0, 3.0, 0.0, 3.0, 0.0};
const std::vector<Real> kMultiplier{0.75};
const std::vector<Point> kPoints{{1.0, 2.0, 3.0}, {-4.0, 6.0, -1.0}, {-4.0, 2.0, 3.0}};

Quadratic problem(Structure structure = Structure::Dense)
{
    const std::vector<Bound> variables{{.lower = kLower, .upper = kUpper, .own = kWide},
                                       {.lower = kLower, .upper = kUpper},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0, 1.0}, .quadratic = kRow},
                                 .bound = {.lower = 0.0, .upper = 9.0}}};
    return {{.linear = {1.0, -2.0, 0.5}, .quadratic = kCurved}, variables, rows, structure};
}

Quadratic quadrant(Band own = kTight)
{
    const std::vector<Bound> variables(2, {.lower = 0.0, .upper = kInfinity, .own = own});
    return {{.linear = {1.0, 1.0}, .quadratic = {}}, variables, {}};
}

void widen(Shaped &inner)
{
    inner.size.variables = 2;
    inner.lower = {0.0, 0.0};
    inner.upper = {kInfinity, kInfinity};
    inner.own = {kWide, kWide};
    inner.triangle = {2, {0, 1, 2}, {0, 1}};
}

Pair signed_pair(Real first, Real second)
{
    return {.p = {.variable = 0, .sign = first, .bound = first > 0.0 ? kLower : kUpper},
            .q = {.variable = 2, .sign = second, .bound = 0.0}};
}

std::vector<Pairs> families()
{
    return {{signed_pair(1.0, 1.0)},
            {signed_pair(1.0, -1.0)},
            {signed_pair(-1.0, 1.0)},
            {signed_pair(-1.0, -1.0)},
            {signed_pair(1.0, 1.0), signed_pair(-1.0, -1.0)},
            {kFirst, {.p = kFirst.q, .q = {.variable = 1, .sign = -1.0, .bound = kUpper}}}};
}

Point moved(const Point &x, std::size_t j, Real step)
{
    Point shifted = x;
    shifted[j] += step;
    return shifted;
}

Point gradient_of(Problem &problem, const Point &x)
{
    Point gradient(x.size());
    problem.gradient(x, gradient);
    return gradient;
}

Point hessian_of(Problem &problem, const Point &x, Real weight, std::span<const Real> weights)
{
    Point values(to_size(problem.hessian_pattern().entries()), kStale);
    problem.hessian(x, weight, weights, values);
    return values;
}

Standings falling(std::span<const Real> slopes = kLevel)
{
    Standings standings;
    for (const Real mu : {8e-3, 4e-3, 2e-3, 1e-3})
    {
        standings.push_back({.mu = mu, .slopes = slopes});
    }
    return standings;
}

bool raised(Problem &penalty, const Point &x, const Standings &standings = falling())
{
    bool any = false;
    for (const Standing &standing : standings)
    {
        any = penalty.reweight(standing, x) || any;
    }
    return any;
}

void expect_gradient(Problem &problem, const Point &x)
{
    const Point gradient = gradient_of(problem, x);
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        const Real ahead = problem.objective(moved(x, j, kStep));
        const Real behind = problem.objective(moved(x, j, -kStep));
        EXPECT_NEAR(gradient[j], (ahead - behind) / (2.0 * kStep), kNear) << "variable " << j;
    }
}

void expect_hessian(Problem &problem, const Point &x)
{
    const Point none(to_size(problem.shape().rows), 0.0);
    const Point values = hessian_of(problem, x, kWeight, none);
    const biyos::linalg::Pattern &pattern = problem.hessian_pattern();
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        const Point ahead = gradient_of(problem, moved(x, j, kStep));
        const Point behind = gradient_of(problem, moved(x, j, -kStep));
        for (Offset k = pattern.starts()[j]; k < pattern.starts()[j + 1]; ++k)
        {
            const std::size_t i = to_size(pattern.rows()[to_size(k)]);
            const Real change = kWeight * (ahead[i] - behind[i]) / (2.0 * kStep);
            EXPECT_NEAR(values[to_size(k)], change, kNear) << "entry " << i << " " << j;
        }
    }
}

class PenaltyTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        const auto keep = [this](const Event &event) { events.push_back(event); };
        env.events().add_hook(EventKind::Message, EventLevel::Debug, keep);
    }

    Problem &penalized(Problem &inner, const Pairs &pairs)
    {
        return brick.prepare(inner, pairs, tolerances, {env.stream(), tree});
    }

    std::vector<Index> rows_of(Structure structure, const Pairs &pairs)
    {
        Quadratic inner = problem(structure);
        const std::span<const Index> rows = penalized(inner, pairs).hessian_pattern().rows();
        return {rows.begin(), rows.end()};
    }

    std::vector<std::string> penalties() const
    {
        std::vector<std::string> values;
        for (const Event &event : events)
        {
            EXPECT_EQ(event.level, EventLevel::Debug);
            EXPECT_EQ(event.module, "ipm");
            EXPECT_EQ(event.text, "pair penalty raised");
            EXPECT_EQ(event.fields.at(0).name, "penalty");
            values.push_back(event.fields.at(0).value);
        }
        return values;
    }

    Env env;
    std::vector<Event> events;
    Tolerances tolerances{Lookup(env.options())};
    TimingTree tree;
    Penalty brick;
};

}

TEST_F(PenaltyTest, Objective)
{
    Quadratic inner = problem();
    Problem &penalty = penalized(inner, {kMixed});
    for (const Point &x : kPoints)
    {
        const Real p = x[0] - relaxed_lower(kLower, kWide, tolerances);
        const Real q = relaxed_upper(kUpper, {}, tolerances) - x[1];
        EXPECT_DOUBLE_EQ(penalty.objective(x), inner.objective(x) + p * q);
    }
}

TEST_F(PenaltyTest, Derivatives)
{
    for (const Pairs &pairs : families())
    {
        Quadratic inner = problem();
        Problem &penalty = penalized(inner, pairs);
        for (const Point &x : kPoints)
        {
            expect_gradient(penalty, x);
            expect_hessian(penalty, x);
        }
    }
}

TEST_F(PenaltyTest, Unweighted)
{
    for (const Pairs &pairs : families())
    {
        Quadratic inner = problem();
        Problem &penalty = penalized(inner, pairs);
        for (const Point &x : kPoints)
        {
            EXPECT_EQ(hessian_of(penalty, x, 0.0, kMultiplier),
                      hessian_of(inner, x, 0.0, kMultiplier));
        }
    }
}

TEST_F(PenaltyTest, Overlay)
{
    const Pair second{.p = {.variable = 2}, .q = {.variable = 1}};
    const std::vector<Index> dense{0, 1, 2, 1, 2, 2};
    EXPECT_EQ(rows_of(Structure::Dense, {kFirst}), dense);
    EXPECT_EQ(rows_of(Structure::Diagonal, {kFirst}), (std::vector<Index>{0, 2, 1, 2}));
    EXPECT_EQ(rows_of(Structure::Diagonal, {kFirst, kFirst}), (std::vector<Index>{0, 2, 1, 2}));
    EXPECT_EQ(rows_of(Structure::Diagonal, {kFirst, second}), (std::vector<Index>{0, 2, 1, 2, 2}));
}

TEST_F(PenaltyTest, Placed)
{
    Quadratic inner = problem(Structure::Diagonal);
    Problem &penalty = penalized(inner, {kFirst});
    for (const Point &x : kPoints)
    {
        const Point bare = hessian_of(inner, x, kWeight, kMultiplier);
        EXPECT_EQ(hessian_of(penalty, x, kWeight, kMultiplier),
                  (Point{bare[0], kWeight, bare[1], bare[2]}));
    }
}

TEST_F(PenaltyTest, Stays)
{
    Quadratic inner = problem(Structure::Diagonal);
    Problem &penalty = penalized(inner, {kFirst});
    const biyos::linalg::Pattern *pattern = &penalty.hessian_pattern();
    for (const Point &x : kPoints)
    {
        hessian_of(penalty, x, kWeight, kMultiplier);
        EXPECT_EQ(&penalty.hessian_pattern(), pattern);
        EXPECT_EQ(pattern->entries(), 4);
    }
}

TEST_F(PenaltyTest, Rows)
{
    Quadratic inner = problem();
    Problem &penalty = penalized(inner, {kFirst});
    const Point &x = kPoints.front();
    Point rows(1);
    Point expected(1);
    Point jacobian(3);
    Point bare(3);
    penalty.rows(x, rows);
    inner.rows(x, expected);
    penalty.jacobian(x, jacobian);
    inner.jacobian(x, bare);
    EXPECT_EQ(rows, expected);
    EXPECT_EQ(jacobian, bare);
    EXPECT_EQ(penalty.jacobian_pattern().entries(), inner.jacobian_pattern().entries());
    EXPECT_EQ(penalty.row_bounds().upper[0], 9.0);
}

TEST_F(PenaltyTest, Trial)
{
    Shaped inner;
    widen(inner);
    inner.trial_value = 7.0;
    inner.trial_row = 2.0;
    Problem &penalty = penalized(inner, {kQuadrant});
    const Real relaxed = relaxed_lower(0.0, kWide, tolerances);
    Point rows(1);
    EXPECT_DOUBLE_EQ(penalty.trial(Point{1.0, 2.0}, rows), 7.0 + (1.0 - relaxed) * (2.0 - relaxed));
    EXPECT_EQ(rows, Point{2.0});
}

TEST_F(PenaltyTest, Forwarded)
{
    Shaped inner;
    widen(inner);
    inner.scale = 3.0;
    Problem &penalty = penalized(inner, {kQuadrant});
    const Point x{0.0, 0.0};
    EXPECT_FALSE(penalty.reweight(kStanding, x));
    expect_same(inner.standing, kStanding);
    EXPECT_EQ(inner.seen, x);
    inner.reweighted = true;
    EXPECT_TRUE(penalty.reweight(kStanding, x));
    EXPECT_EQ(penalty.restoration_scale({}), 3.0);
}

TEST_F(PenaltyTest, Followed)
{
    Quadratic inner = problem();
    Problem &penalty = penalized(inner, {kMixed});
    for (const Real distance : {0.25, 0.0, 0.125})
    {
        SCOPED_TRACE(distance);
        const std::array lower{kLower - distance, kLower, -kInfinity};
        const std::array upper{kUpper, kUpper + distance, kInfinity};
        penalty.follow({.lower = lower, .upper = upper, .own = inner.variable_bounds().own});
        for (const Point &x : kPoints)
        {
            const Real gap = (x[0] - lower[0]) * (upper[1] - x[1]);
            EXPECT_DOUBLE_EQ(penalty.objective(x), inner.objective(x) + gap);
            expect_gradient(penalty, x);
            expect_hessian(penalty, x);
        }
    }
}

TEST_F(PenaltyTest, Inside)
{
    Quadratic inner = problem();
    Problem &penalty = penalized(inner, {kMixed});
    const std::array lower{kLower + 1.0, kLower, -kInfinity};
    const std::array upper{kUpper, kUpper - 1.0, kInfinity};
    penalty.follow({.lower = lower, .upper = upper, .own = inner.variable_bounds().own});
    for (const Point &x : kPoints)
    {
        const Real gap = (x[0] - kLower) * (kUpper - x[1]);
        EXPECT_DOUBLE_EQ(penalty.objective(x), inner.objective(x) + gap);
    }
}

TEST_F(PenaltyTest, Kept)
{
    Quadratic inner = problem();
    Problem &penalty = penalized(inner, {kMixed});
    const Bounds own = inner.variable_bounds();
    const Point &x = kPoints.front();
    const Real unmoved = penalty.objective(x);
    const std::vector<Real> none(own.lower.size(), -kInfinity);
    const std::vector<Real> all(own.upper.size(), kInfinity);
    penalty.follow({.lower = kMovedLower, .upper = kMovedUpper, .own = own.own});
    EXPECT_NE(penalty.objective(x), unmoved);
    penalty.follow({.lower = none, .upper = all, .own = own.own});
    EXPECT_EQ(penalty.objective(x), unmoved);
}

TEST_F(PenaltyTest, Judged)
{
    Quadratic inner = quadrant(kWide);
    Problem &penalty = penalized(inner, {kQuadrant});
    const Bounds own = inner.variable_bounds();
    penalty.follow({.lower = std::array{-0.4, -0.4}, .upper = own.upper, .own = own.own});
    EXPECT_FALSE(raised(penalty, {0.2, 0.2}, kHeld));
    EXPECT_TRUE(raised(penalty, {0.6, 0.6}, kHeld));
}

TEST_F(PenaltyTest, Extents)
{
    Shaped inner;
    widen(inner);
    inner.edges = {{.lower = 0.0}, {.upper = 1.0}};
    const Problem &penalty = penalized(inner, {kQuadrant});
    const std::vector<Extent> extents = penalty.extents(penalty.variable_bounds());
    ASSERT_EQ(extents.size(), 2U);
    EXPECT_EQ(extents[0].lower, 0.0);
    EXPECT_EQ(extents[1].upper, 1.0);
}

TEST_F(PenaltyTest, Weighted)
{
    Shaped inner;
    widen(inner);
    EXPECT_FALSE(inner.weighted());
    EXPECT_TRUE(penalized(inner, {kQuadrant}).weighted());
}

TEST_F(PenaltyTest, Both)
{
    Shaped inner;
    widen(inner);
    inner.reweighted = true;
    Problem &penalty = penalized(inner, {kQuadrant});
    for (int k = 0; k < 3; ++k)
    {
        EXPECT_TRUE(penalty.reweight(kSmall, kInside));
    }
    EXPECT_EQ(penalties(), std::vector<std::string>{text_of(10.0)});
}

TEST_F(PenaltyTest, Raised)
{
    Quadratic inner = quadrant();
    Problem &penalty = penalized(inner, {kQuadrant});
    const std::vector<Real> bare = hessian_of(inner, kInside, kWeight, {});
    EXPECT_FALSE(penalty.reweight(kSmall, kInside));
    EXPECT_FALSE(penalty.reweight(kSmall, kInside));
    EXPECT_NEAR(hessian_of(penalty, kInside, kWeight, {})[1], bare[1] + kWeight, kNear);
    EXPECT_TRUE(penalty.reweight(kSmall, kInside));
    EXPECT_NEAR(hessian_of(penalty, kInside, kWeight, {})[1], bare[1] + 10.0 * kWeight, kNear);
    expect_gradient(penalty, kInside);
    expect_hessian(penalty, kInside);
}

TEST_F(PenaltyTest, Closed)
{
    Quadratic inner = quadrant();
    EXPECT_FALSE(raised(penalized(inner, {kQuadrant}), {1.0, 1e-3}));
    EXPECT_TRUE(penalties().empty());
}

TEST_F(PenaltyTest, Each)
{
    const std::vector<Bound> variables(4, {.lower = 0.0, .upper = kInfinity, .own = kTight});
    Quadratic inner{{.linear = Point(4, 1.0), .quadratic = {}}, variables, {}};
    const Pairs pairs{kQuadrant, {.p = {.variable = 2}, .q = {.variable = 3}}};
    EXPECT_FALSE(raised(penalized(inner, pairs), {1.0, 8e-3, 1.0, 8e-3}));
    EXPECT_TRUE(raised(penalized(inner, pairs), {1.0, 2e-3, 1.0, 14e-3}));
    EXPECT_TRUE(raised(penalized(inner, pairs), {1.0, 14e-3, 1.0, 2e-3}));
}

TEST_F(PenaltyTest, Pulled)
{
    Quadratic inner = quadrant();
    const Point pulling{-3.0, -2.0};
    EXPECT_TRUE(raised(penalized(inner, {kQuadrant}), kInside, falling(pulling)));
}

TEST_F(PenaltyTest, Travelling)
{
    Quadratic inner = quadrant();
    const Point rising{40.0, 0.0};
    EXPECT_FALSE(raised(penalized(inner, {kQuadrant}), {20.0, 20.0}, falling(rising)));
    EXPECT_TRUE(raised(penalized(inner, {kQuadrant}), {20.0, 20.0}, falling()));
}

TEST_F(PenaltyTest, Within)
{
    Quadratic inner = quadrant(kWide);
    const Real edge = kWide.absolute + relaxed_lower(0.0, kWide, tolerances);
    EXPECT_FALSE(raised(penalized(inner, {kQuadrant}), {edge, 1e3}));
    EXPECT_FALSE(raised(penalized(inner, {kQuadrant}), {1e3, edge}));
    EXPECT_TRUE(raised(penalized(inner, {kQuadrant}), {0.51, 1e3}));
    EXPECT_TRUE(raised(penalized(inner, {kQuadrant}), {1e3, 0.51}));
}

TEST_F(PenaltyTest, Neither)
{
    const std::vector<Bound> variables(4, {.lower = 0.0, .upper = kInfinity, .own = kWide});
    Quadratic inner{{.linear = Point(4, 1.0), .quadratic = {}}, variables, {}};
    const Pairs pairs{kQuadrant, {.p = {.variable = 2}, .q = {.variable = 3}}};
    const Point x{0.49, 1e3, 1.0, 1.0};
    const Point rising{0.0, 0.0, 5.0, 0.0};
    EXPECT_FALSE(raised(penalized(inner, pairs), x, falling(rising)));
    EXPECT_TRUE(raised(penalized(inner, pairs), x));
}

TEST_F(PenaltyTest, Apart)
{
    Quadratic inner = quadrant(kWide);
    for (const Point &x : {Point{0.4, 0.4}, Point{0.49, 2.0}, Point{2.0, 0.49}})
    {
        EXPECT_FALSE(raised(penalized(inner, {kQuadrant}), x, kHeld));
    }
    EXPECT_FALSE(raised(penalized(inner, {kQuadrant}), {0.6, 0.6}, Standings(4, kUnit)));
    EXPECT_TRUE(raised(penalized(inner, {kQuadrant}), {0.6, 0.6}, kHeld));
}

TEST_F(PenaltyTest, Allowed)
{
    constexpr Band kQuarter{.absolute = 0.0, .relative = 0.25};
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kInfinity, .own = kTight},
                                       {.lower = 0.0, .upper = kInfinity, .own = kTight},
                                       {.lower = 4.0, .upper = kInfinity, .own = kQuarter},
                                       {.lower = 8.0, .upper = kInfinity, .own = kQuarter}};
    Quadratic inner{{.linear = Point(4, 1.0), .quadratic = {}}, variables, {}};
    const Pairs pairs{kQuadrant,
                      {.p = {.variable = 2, .bound = 4.0}, .q = {.variable = 3, .bound = 8.0}}};
    EXPECT_FALSE(raised(penalized(inner, pairs), {0.0, 0.0, 4.9, 11.0}, kHeld));
    EXPECT_FALSE(raised(penalized(inner, pairs), {0.0, 0.0, 5.5, 9.9}, kHeld));
    EXPECT_TRUE(raised(penalized(inner, pairs), {0.0, 0.0, 5.5, 11.0}, kHeld));
}

TEST_F(PenaltyTest, Announced)
{
    Quadratic inner = quadrant();
    Problem &penalty = penalized(inner, {kQuadrant});
    int raises = 0;
    for (int k = 0; k < 40; ++k)
    {
        raises += penalty.reweight(kSmall, kInside) ? 1 : 0;
    }
    EXPECT_EQ(raises, 8);
    ASSERT_EQ(penalties().size(), 8U);
    EXPECT_EQ(penalties().front(), text_of(10.0));
    EXPECT_EQ(penalties()[1], text_of(100.0));
    EXPECT_EQ(penalties().back(), text_of(Dynamic::kCap));
    EXPECT_FALSE(penalty.reweight(kSmall, Point{0.0, 0.0}));
    EXPECT_NEAR(hessian_of(penalty, kInside, 1.0, {})[1], Dynamic::kCap, kNear);
}

TEST_F(PenaltyTest, Timed)
{
    Quadratic inner = quadrant();
    Problem &penalty = penalized(inner, {kQuadrant});
    Point gradient(2);
    penalty.objective(kInside);
    penalty.trial(kInside, {});
    penalty.gradient(kInside, gradient);
    hessian_of(penalty, kInside, 1.0, {});
    EXPECT_TRUE(tree.nodes().empty());
    penalty.reweight(kSmall, kInside);
    penalty.reweight(kSmall, kInside);
    EXPECT_EQ(spans(tree, TimingTree::kNone), (Spans{{"pairs", 2}}));
}

TEST_F(PenaltyTest, Starts)
{
    Quadratic inner = problem();
    inner.set_multipliers({4.0}, {1.0, 2.0, 3.0});
    const Problem &penalty = penalized(inner, {kFirst});
    EXPECT_EQ(penalty.multiplier_starts().rows[0], 4.0);
    EXPECT_EQ(penalty.multiplier_starts().variables[2], 3.0);
}
