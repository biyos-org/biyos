#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/pair.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/relaxation.hpp"
#include "ipm/pairs/penalty.hpp"
#include "linalg/sparse/pattern.hpp"
#include "quadratic.hpp"
#include "shaped.hpp"
#include "standing.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <span>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Env;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Offset;
using biyos::Real;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::ipm::Pair;
using biyos::ipm::Penalty;
using biyos::ipm::Problem;
using biyos::ipm::relaxed_lower;
using biyos::ipm::relaxed_upper;
using biyos::test::Bound;
using biyos::test::expect_same;
using biyos::test::kStanding;
using biyos::test::Quadratic;
using biyos::test::Row;
using biyos::test::Shaped;
using biyos::test::Structure;

using Pairs = std::vector<Pair>;
using Point = std::vector<Real>;

constexpr Real kLower = -3.0;
constexpr Real kUpper = 5.0;
constexpr Real kWeight = 2.5;
constexpr Real kStep = 1e-3;
constexpr Real kNear = 1e-9;
constexpr Band kWide{.absolute = 0.5, .relative = 0.0};
constexpr Pair kFirst{.p = {.variable = 0, .sign = 1.0, .bound = kLower},
                      .q = {.variable = 2, .sign = 1.0, .bound = 0.0}};
constexpr Pair kQuadrant{.p = {.variable = 0}, .q = {.variable = 1}};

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
    Point values(to_size(problem.hessian_pattern().entries()));
    problem.hessian(x, weight, weights, values);
    return values;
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

    Env env;
    Tolerances tolerances{Lookup(env.options())};
    TimingTree tree;
    Penalty brick;
};

}

TEST_F(PenaltyTest, Objective)
{
    Quadratic inner = problem();
    const Pair pair{.p = {.variable = 0, .sign = 1.0, .bound = kLower},
                    .q = {.variable = 1, .sign = -1.0, .bound = kUpper}};
    Problem &penalty = penalized(inner, {pair});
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

TEST_F(PenaltyTest, Starts)
{
    Quadratic inner = problem();
    inner.set_multipliers({4.0}, {1.0, 2.0, 3.0});
    const Problem &penalty = penalized(inner, {kFirst});
    EXPECT_EQ(penalty.multiplier_starts().rows[0], 4.0);
    EXPECT_EQ(penalty.multiplier_starts().variables[2], 3.0);
}
