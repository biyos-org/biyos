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
#include <optional>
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
using biyos::to_index;
using biyos::Tolerances;
using biyos::presolve::Bounds;
using biyos::presolve::Column;
using biyos::presolve::Matrix;
using biyos::presolve::Queue;
using biyos::presolve::Range;
using biyos::presolve::Reduction;
using biyos::presolve::Row;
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

std::vector<Index> rows_of(const Sample &sample)
{
    std::vector<Index> rows(sample.lines.size());
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        rows[i] = to_index(i);
    }
    return rows;
}

Model sample_model(const Sample &sample)
{
    const std::array columns{biyos::test::column(sample.column.lower, sample.column.upper)};
    Model model = biyos::test::model_of(columns, sample.lines);
    model.set_tolerances(Family::Constraint, rows_of(sample), sample.absolute, sample.relative);
    const std::array<Index, 1> first{0};
    const Real own = sample.column.band.absolute;
    model.set_tolerances(Family::Variable, first, std::array{own}, std::array{own});
    return model;
}

Line leaned(const Line &line, Real lean)
{
    Line wide = line;
    wide.terms.push_back({.variable = 1, .coefficient = lean * line.terms[0].coefficient});
    return wide;
}

Model parallel_model(const Sample &sample, Real lean)
{
    const std::array columns{biyos::test::column(sample.column.lower, sample.column.upper),
                             biyos::test::column(-kSpread, kSpread)};
    std::vector<Line> lines;
    for (const Line &line : sample.lines)
    {
        lines.push_back(leaned(line, lean));
    }
    Model model = biyos::test::model_of(columns, lines);
    model.set_tolerances(Family::Constraint, rows_of(sample), sample.absolute, sample.relative);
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

Bounds user_of(const Row &row)
{
    return {.lower = row.box.lower, .upper = row.box.upper, .band = row.own};
}

bool row_holds(const Tolerances &tolerances, const Matrix &matrix, Index i, Real x, Real room)
{
    const Row &row = matrix.row(i);
    const Bounds user = user_of(row);
    const Real coefficient = coefficient_of(matrix, i);
    const Real value = coefficient * x + row.constant;
    const Real size = std::abs(coefficient * x) + std::abs(row.constant) +
                      finite_or_zero(user.lower) + finite_or_zero(user.upper);
    const Real rounding = kRoundings * kEpsilon * size + std::abs(coefficient) * room;
    return within(tolerances, value, user, rounding);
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
    const Row &row = matrix.row(i);
    Real rounding = 0.0;
    for (const Real bound : {row.box.lower, row.box.upper})
    {
        if (std::isfinite(bound))
        {
            const Real allowance = tolerances.allowance(bound, row.own);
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

void accept_row(Accepted &accepted,
                const Tolerances &tolerances,
                const Matrix &matrix,
                Index i,
                Range range,
                Real widening)
{
    const Real constant = matrix.row(i).constant;
    const Real coefficient = coefficient_of(matrix, i);
    const Real first = (range.lower - constant) / coefficient;
    const Real second = (range.upper - constant) / coefficient;
    const Real room = widening * rounding_of(matrix, i, tolerances);
    accept(accepted, (std::min)(first, second) - room, (std::max)(first, second) + room);
}

Range accepted_of(const Tolerances &tolerances, const Row &row)
{
    const auto [lower, upper] = tolerances.accepted(row.box.lower, row.box.upper, row.own);
    return {.lower = lower, .upper = upper};
}

bool feasible(const Tolerances &tolerances, const Matrix &matrix, const Bounds &user, Real widening)
{
    Accepted accepted{.lower = user.lower, .upper = user.upper};
    for (Index i = 0; i < matrix.n_rows(); ++i)
    {
        const Range range = accepted_of(tolerances, matrix.row(i));
        accept_row(accepted, tolerances, matrix, i, range, widening);
    }
    return accepted.lower <= accepted.upper;
}

bool compatible(const Tolerances &tolerances, const Matrix &matrix, Index stayer, Real widening)
{
    Accepted accepted{.lower = -kInfinity, .upper = kInfinity};
    for (Index i = 0; i < matrix.n_rows(); ++i)
    {
        const Row &row = matrix.row(i);
        const Range range = i == stayer ? row.box : accepted_of(tolerances, row);
        accept_row(accepted, tolerances, matrix, i, range, widening);
    }
    return accepted.lower <= accepted.upper;
}

std::vector<Real> points_of(const Tolerances &tolerances, const Bounds &bounds)
{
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

std::optional<Index> stayer_of(const Reduction &reduction)
{
    if (reduction.conflict)
    {
        return reduction.conflict->other;
    }
    if (to_index(reduction.steps.size()) + 1 != kLines)
    {
        return std::nullopt;
    }
    return reduction.steps.front().into;
}

Real position_of(const Matrix &matrix, Index i, Real value)
{
    return (value - matrix.row(i).constant) / coefficient_of(matrix, i);
}

Real conversion_of(const Matrix &matrix, Index i, Real value)
{
    const Real size = std::abs(value) + std::abs(matrix.row(i).constant);
    return kRoundings * kEpsilon * size / std::abs(coefficient_of(matrix, i));
}

bool rows_hold(const Tolerances &tolerances, const Matrix &matrix, Index stayer, Real value)
{
    const Real x = position_of(matrix, stayer, value);
    const Real room = floor_of(tolerances, matrix) + conversion_of(matrix, stayer, value);
    bool holds = true;
    for (Index i = 0; i < matrix.n_rows(); ++i)
    {
        holds = holds && row_holds(tolerances, matrix, i, x, room);
    }
    return holds;
}

struct Nearly
{
    std::vector<Line> lines;
    Real far;
};

Line opposed(Real first, Real second, Real upper)
{
    return {
        .constant = 0.0,
        .terms = {{.variable = 0, .coefficient = first}, {.variable = 1, .coefficient = -second}},
        .lower = -kInfinity,
        .upper = upper};
}

Real nudged(Engine &engine, Real value)
{
    return value * (1.0 + (between(engine, 0.0, 2.0) - 1.0) * kEpsilon);
}

Nearly nearly_parallel(Engine &engine)
{
    const Real coefficient = between(engine, 1.0, 2.0);
    const Real ratio = std::ldexp(1.0, -static_cast<int>(engine() % 4U));
    const Real first = nudged(engine, ratio * coefficient);
    const Real second = nudged(engine, ratio * coefficient);
    const Real upper = -kFeastol * uniform(engine);
    return {.lines = {opposed(coefficient, coefficient, kSpread), opposed(first, second, upper)},
            .far = std::ldexp(1.0, 20 + static_cast<int>(engine() % 20U))};
}

Real activity_at(const Matrix &matrix, Index i, Real x)
{
    Real activity = matrix.row(i).constant;
    for (const biyos::presolve::Entry &entry : matrix.row_entries(i))
    {
        activity += entry.coefficient * x;
    }
    return activity;
}

bool met(const Tolerances &tolerances, const Matrix &matrix, Index i, Real x)
{
    return within(tolerances, activity_at(matrix, i, x), matrix.row(i).bounds, 0.0);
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
        const std::vector<Real> points = points_of(tolerances, column.bounds);
        if (points.size() == 1)
        {
            ++pins;
            EXPECT_GE(points[0], user.lower) << "model " << k;
            EXPECT_LE(points[0], user.upper) << "model " << k;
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

TEST_F(BandTest, DuplicateKeepsSources)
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
        const Real lean = signed_power(engine, -1.0, 1.0);
        Reduction reduction = biyos::test::reduction_of(parallel_model(sample, lean));
        const Matrix &matrix = reduction.matrix;
        Queue changes;
        made("duplicate")->reduce(queue, reduction, changes);
        const std::optional<Index> stayer = stayer_of(reduction);
        if (!stayer)
        {
            continue;
        }
        if (reduction.conflict)
        {
            ++conflicts;
            EXPECT_FALSE(compatible(tolerances, matrix, *stayer, kWidened)) << "model " << k;
            continue;
        }
        if (!compatible(tolerances, matrix, *stayer, kExact))
        {
            continue;
        }
        const Row &row = matrix.row(*stayer);
        const std::vector<Real> points = points_of(tolerances, row.bounds);
        if (points.size() == 1)
        {
            ++pins;
            EXPECT_GE(points[0], row.box.lower) << "model " << k;
            EXPECT_LE(points[0], row.box.upper) << "model " << k;
        }
        else
        {
            ++boxes;
        }
        for (const Real value : points)
        {
            EXPECT_TRUE(rows_hold(tolerances, matrix, *stayer, value))
                << "model " << k << " at " << value;
        }
    }
    EXPECT_GT(pins, 0);
    EXPECT_GT(boxes, 0);
    EXPECT_GT(conflicts, 0);
}

TEST_F(BandTest, NearlyParallel)
{
    const Tolerances tolerances = biyos::test::tolerances_at(kFeastol);
    const Queue queue{.rows = {0, 1}, .columns = {}};
    Engine engine(kSeed);
    int merged = 0;
    int separate = 0;
    for (int k = 0; k < kModels; ++k)
    {
        const Nearly sample = nearly_parallel(engine);
        const std::array columns{biyos::test::column(0.0, sample.far),
                                 biyos::test::column(0.0, sample.far)};
        Reduction reduction =
            biyos::test::reduction_of(biyos::test::model_of(columns, sample.lines));
        const Matrix &matrix = reduction.matrix;
        Queue changes;
        made("duplicate")->reduce(queue, reduction, changes);
        ASSERT_FALSE(reduction.conflict.has_value()) << "model " << k;
        if (reduction.steps.empty())
        {
            ++separate;
            continue;
        }
        ++merged;
        const biyos::presolve::Step &step = reduction.steps.front();
        if (met(tolerances, matrix, step.into, sample.far))
        {
            EXPECT_TRUE(met(tolerances, matrix, step.row, sample.far)) << "model " << k;
        }
    }
    EXPECT_GT(merged, 0);
    EXPECT_GT(separate, 0);
}
