#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"
#include "registered.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

namespace
{

using biyos::Family;
using biyos::Index;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::Model;
using biyos::Real;
using biyos::Tolerances;
using biyos::presolve::Bounds;
using biyos::presolve::Column;
using biyos::presolve::Matrix;
using biyos::presolve::Queue;
using biyos::presolve::Reduction;
using biyos::test::Line;

using Engine = std::mt19937_64;

constexpr std::uint64_t kSeed = 20261222;
constexpr int kModels = 4000;
constexpr Index kLines = 4;
constexpr Real kFeastol = 1e-6;
constexpr Real kRoundings = 8.0;
constexpr Real kCoefficients = 5.0;
constexpr Real kOffsets = 9.0;
constexpr Real kTolerances = 9.0;
constexpr Real kSpread = 10.0;
constexpr Real kExact = 0.0;
constexpr Real kWidened = 1.0;

Real uniform(Engine &engine)
{
    return std::ldexp(static_cast<Real>(engine() >> 11U), -53);
}

Real between(Engine &engine, Real low, Real high)
{
    return low + (high - low) * uniform(engine);
}

bool coin(Engine &engine)
{
    return (engine() & 1U) == 0U;
}

Real signed_power(Engine &engine, Real low, Real high)
{
    const Real magnitude = std::pow(10.0, between(engine, low, high));
    return coin(engine) ? magnitude : -magnitude;
}

Real tolerance(Engine &engine)
{
    return std::pow(10.0, between(engine, -kTolerances, -3.0));
}

struct Sample
{
    Bounds column;
    std::vector<Line> lines;
    std::vector<Real> absolute;
    std::vector<Real> relative;
};

Real near(Engine &engine, Real bound)
{
    const Real anchor = std::isfinite(bound) ? bound : between(engine, -kSpread, kSpread);
    return anchor + signed_power(engine, -kOffsets, 1.0);
}

Line line_of(Engine &engine, const Bounds &column)
{
    const Real coefficient = signed_power(engine, -kCoefficients, kCoefficients);
    const Real constant = coin(engine) ? 0.0 : between(engine, -kSpread, kSpread);
    Real low = coin(engine) ? -kInfinity : near(engine, column.lower);
    Real high = coin(engine) ? kInfinity : near(engine, column.upper);
    if (low > high)
    {
        std::swap(low, high);
    }
    const Real first = coefficient * low + constant;
    const Real second = coefficient * high + constant;
    return {.constant = constant,
            .terms = {{.variable = 0, .coefficient = coefficient}},
            .lower = (std::min)(first, second),
            .upper = (std::max)(first, second)};
}

Sample sample_of(Engine &engine)
{
    const Real lower = coin(engine) ? between(engine, -kSpread, kSpread) : -kInfinity;
    const Real width = std::pow(10.0, between(engine, -kOffsets, 1.0));
    const Real upper = coin(engine) ? (std::isfinite(lower) ? lower + width : 0.0) : kInfinity;
    const Real own = tolerance(engine);
    Sample sample{
        .column = {.lower = lower, .upper = upper, .band = {.absolute = own, .relative = own}},
        .lines = {},
        .absolute = {},
        .relative = {}};
    for (Index i = 0; i < kLines; ++i)
    {
        sample.lines.push_back(line_of(engine, sample.column));
        sample.absolute.push_back(tolerance(engine));
        sample.relative.push_back(coin(engine) ? 0.0 : tolerance(engine));
    }
    return sample;
}

Model sample_model(const Sample &sample)
{
    const std::array columns{biyos::test::column(sample.column.lower, sample.column.upper)};
    Model model = biyos::test::model_of(columns, sample.lines);
    std::vector<Index> rows(sample.lines.size());
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        rows[i] = biyos::to_index(i);
    }
    model.set_tolerances(Family::Constraint, rows, sample.absolute, sample.relative);
    const std::array<Index, 1> first{0};
    const Real own = sample.column.band.absolute;
    model.set_tolerances(Family::Variable, first, std::array{own}, std::array{own});
    return model;
}

Real finite_or_zero(Real value)
{
    return std::isfinite(value) ? std::abs(value) : 0.0;
}

bool within(const Tolerances &tolerances, Real value, const Bounds &bounds, Real rounding)
{
    return tolerances.satisfies_lower(value + rounding, bounds.lower, bounds.band) &&
           tolerances.satisfies_upper(value - rounding, bounds.upper, bounds.band);
}

Real coefficient_of(const Matrix &matrix, Index i)
{
    return matrix.row_entries(i)[0].coefficient;
}

bool row_holds(const Tolerances &tolerances, const Matrix &matrix, Index i, Real x, Real room)
{
    const biyos::presolve::Row &row = matrix.row(i);
    const Real coefficient = coefficient_of(matrix, i);
    const Real value = coefficient * x + row.constant;
    const Real size = std::abs(coefficient * x) + std::abs(row.constant) +
                      finite_or_zero(row.bounds.lower) + finite_or_zero(row.bounds.upper);
    const Real rounding = kRoundings * kEpsilon * size + std::abs(coefficient) * room;
    return within(tolerances, value, row.bounds, rounding);
}

bool all_hold(const Tolerances &tolerances,
              const Reduction &reduction,
              const Bounds &user,
              Real x,
              Real room)
{
    const Matrix &matrix = reduction.matrix;
    const Real size = std::abs(x) + finite_or_zero(user.lower) + finite_or_zero(user.upper);
    bool holds = within(tolerances, x, user, kRoundings * kEpsilon * size + room);
    for (Index i = 0; i < matrix.n_rows(); ++i)
    {
        if (!matrix.row(i).kept)
        {
            holds = holds && row_holds(tolerances, matrix, i, x, room);
        }
    }
    return holds;
}

Real rounding_of(const Matrix &matrix, Index i, const Tolerances &tolerances)
{
    const biyos::presolve::Row &row = matrix.row(i);
    Real rounding = 0.0;
    for (const Real bound : {row.bounds.lower, row.bounds.upper})
    {
        if (std::isfinite(bound))
        {
            const Real allowance = tolerances.allowance(bound, row.bounds.band);
            const Real size = std::abs(bound) + std::abs(row.constant) + allowance;
            rounding = (std::max)(rounding, kRoundings * kEpsilon * size);
        }
    }
    return rounding / std::abs(coefficient_of(matrix, i));
}

Real floor_of(const Tolerances &tolerances, const Matrix &matrix)
{
    Real floor = 0.0;
    for (Index i = 0; i < matrix.n_rows(); ++i)
    {
        floor = (std::max)(floor, rounding_of(matrix, i, tolerances));
    }
    return floor;
}

Real room_of(const Tolerances &tolerances, const Matrix &matrix, const Bounds &bounds)
{
    const Real size =
        finite_or_zero(bounds.lower) + finite_or_zero(bounds.upper) + bounds.band.absolute;
    return floor_of(tolerances, matrix) + kRoundings * kEpsilon * size;
}

struct Accepted
{
    Real lower;
    Real upper;
};

void accept(Accepted &accepted, Real low, Real high)
{
    accepted.lower = (std::max)(accepted.lower, low);
    accepted.upper = (std::min)(accepted.upper, high);
}

Accepted given_range(const Tolerances &tolerances, const Bounds &user)
{
    return {.lower = user.lower - tolerances.allowance(user.lower, user.band),
            .upper = user.upper + tolerances.allowance(user.upper, user.band)};
}

void accept_row(Accepted &accepted,
                const Tolerances &tolerances,
                const Matrix &matrix,
                Index i,
                Real widening)
{
    const biyos::presolve::Row &row = matrix.row(i);
    const Real coefficient = coefficient_of(matrix, i);
    const Real low = row.bounds.lower - tolerances.allowance(row.bounds.lower, row.bounds.band);
    const Real high = row.bounds.upper + tolerances.allowance(row.bounds.upper, row.bounds.band);
    const Real first = (low - row.constant) / coefficient;
    const Real second = (high - row.constant) / coefficient;
    const Real room = widening * rounding_of(matrix, i, tolerances);
    accept(accepted, (std::min)(first, second) - room, (std::max)(first, second) + room);
}

bool feasible(const Tolerances &tolerances, const Matrix &matrix, const Bounds &user, Real widening)
{
    Accepted accepted = given_range(tolerances, user);
    for (Index i = 0; i < matrix.n_rows(); ++i)
    {
        accept_row(accepted, tolerances, matrix, i, widening);
    }
    return accepted.lower <= accepted.upper;
}

std::vector<Real> points_of(const Tolerances &tolerances, const Column &column)
{
    const Bounds &bounds = column.bounds;
    if (biyos::identical(bounds.lower, bounds.upper))
    {
        return {bounds.lower};
    }
    std::vector<Real> points;
    if (std::isfinite(bounds.lower))
    {
        points.push_back(bounds.lower);
        points.push_back(bounds.lower - tolerances.allowance(bounds.lower, bounds.band));
    }
    if (std::isfinite(bounds.upper))
    {
        points.push_back(bounds.upper);
        points.push_back(bounds.upper + tolerances.allowance(bounds.upper, bounds.band));
    }
    return points;
}

class BandTest : public biyos::test::Registered
{
  protected:
    BandTest()
    {
        env_.options().set_double(biyos::Option::FeasAbs, kFeastol);
        env_.options().set_double(biyos::Option::FeasRel, kFeastol);
    }
};

Queue all_rows()
{
    Queue queue{.rows = {}, .columns = {}};
    for (Index i = 0; i < kLines; ++i)
    {
        queue.rows.push_back(i);
    }
    return queue;
}

}

TEST_F(BandTest, SingletonKeepsSources)
{
    const Tolerances tolerances = biyos::test::tolerances_at(kFeastol);
    const Queue queue = all_rows();
    Engine engine(kSeed);
    int pins = 0;
    int boxes = 0;
    int conflicts = 0;
    for (int k = 0; k < kModels; ++k)
    {
        const Sample sample = sample_of(engine);
        Reduction reduction = biyos::test::reduction_of(sample_model(sample));
        Queue changes;
        made("singleton")->reduce(queue, reduction, changes);
        const Column &column = reduction.matrix.column(0);
        const Bounds user{.lower = sample.column.lower,
                          .upper = sample.column.upper,
                          .band = column.own};
        if (reduction.conflict)
        {
            ++conflicts;
            EXPECT_FALSE(feasible(tolerances, reduction.matrix, user, kWidened)) << "model " << k;
            continue;
        }
        if (!feasible(tolerances, reduction.matrix, user, kExact))
        {
            continue;
        }
        const Real room = room_of(tolerances, reduction.matrix, column.bounds);
        const std::vector<Real> points = points_of(tolerances, column);
        if (points.size() == 1)
        {
            ++pins;
        }
        else
        {
            ++boxes;
        }
        for (const Real x : points)
        {
            EXPECT_TRUE(all_hold(tolerances, reduction, user, x, room))
                << "model " << k << " at " << x;
        }
    }
    EXPECT_GT(pins, 0);
    EXPECT_GT(boxes, 0);
    EXPECT_GT(conflicts, 0);
}
