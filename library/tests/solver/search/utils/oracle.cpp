#include "oracle.hpp"

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "mixed.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "random.hpp"
#include "rig.hpp"
#include "solver/result.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

constexpr std::size_t kMostIntegers = 3;
constexpr std::size_t kMostContinuous = 3;
constexpr std::size_t kMostRows = 3;
constexpr Real kReach = 2.0;
constexpr Real kSpan = 3.0;

Real between(Engine &engine, Real low, Real high)
{
    return low + (high - low) * unit(engine);
}

Real step(Engine &engine)
{
    return static_cast<Real>(pick(engine, 3));
}

std::vector<Real> drawn_values(Engine &engine, std::size_t size, Real low, Real high)
{
    std::vector<Real> values(size);
    for (Real &value : values)
    {
        value = between(engine, low, high);
    }
    return values;
}

Real inside(Engine &engine, const Variable &column)
{
    const Real value = between(engine, column.lower, column.upper);
    return column.kind == VariableKind::Continuous ? value : std::round(value);
}

bool optimal(TerminationStatus status) noexcept
{
    return status == TerminationStatus::Optimal || status == TerminationStatus::LocallySolved;
}

bool empty(TerminationStatus status) noexcept
{
    return status == TerminationStatus::Infeasible ||
           status == TerminationStatus::LocallyInfeasible;
}

Real row_value(const Mixed::Row &row, std::span<const Real> x)
{
    Real value = 0.0;
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        value += row.linear[j] * x[j];
        value += row.squares.empty() ? 0.0 : row.squares[j] * x[j] * x[j];
    }
    return value;
}

}

Recorder::Recorder(tree::Explorer &explorer) : explorer_(explorer) {}

tree::Depths Recorder::depths(const tree::Box &box) const
{
    return explorer_.depths(box);
}

tree::Evaluation Recorder::evaluate(const tree::Node &node, const tree::Box &box, Real incumbent)
{
    const tree::Evaluation evaluation = explorer_.evaluate(node, box, incumbent);
    visits.push_back({.lower = {box.lower().begin(), box.lower().end()},
                      .upper = {box.upper().begin(), box.upper().end()},
                      .evaluation = evaluation});
    return evaluation;
}

void Recorder::accept(const tree::Node &node)
{
    explorer_.accept(node);
}

void Recorder::hold(const tree::Node &node)
{
    explorer_.hold(node);
}

std::span<const tree::Branch> Recorder::split(const tree::Node &node,
                                              const tree::Box &box,
                                              const tree::Bounds &bounds)
{
    return explorer_.split(node, box, bounds);
}

Oracle::Oracle(const Mixed &mixed, const Setup &setup) : reference_(built(mixed), setup) {}

Real Oracle::best(std::span<const Real> lower, std::span<const Real> upper)
{
    return whole(lower, upper).best;
}

Real Oracle::floor(std::span<const Real> lower, std::span<const Real> upper)
{
    return whole(lower, upper).floor;
}

Oracle::Leaf Oracle::whole(std::span<const Real> lower, std::span<const Real> upper)
{
    std::vector<Real> low(lower.begin(), lower.end());
    std::vector<Real> high(upper.begin(), upper.end());
    return enumerated(low, high, 0);
}

Oracle::Leaf Oracle::enumerated(std::vector<Real> &lower,
                                std::vector<Real> &upper,
                                std::size_t column)
{
    if (column == lower.size())
    {
        return solved(lower, upper);
    }
    if (reference_.model.variable(to_index(column)).kind == VariableKind::Continuous)
    {
        return enumerated(lower, upper, column + 1);
    }
    const Real first = std::ceil(lower[column]);
    const Real last = std::floor(upper[column]);
    const Real low = lower[column];
    const Real high = upper[column];
    Leaf least{.best = kInfinity, .floor = kInfinity};
    for (Real value = first; value <= last; value += 1.0)
    {
        lower[column] = value;
        upper[column] = value;
        const Leaf leaf = enumerated(lower, upper, column + 1);
        least.best = (std::min)(least.best, leaf.best);
        least.floor = (std::min)(least.floor, leaf.floor);
    }
    lower[column] = low;
    upper[column] = high;
    return least;
}

Oracle::Leaf Oracle::solved(std::span<const Real> lower, std::span<const Real> upper)
{
    std::vector<Real> key(lower.begin(), lower.end());
    key.insert(key.end(), upper.begin(), upper.end());
    if (const auto found = known_.find(key); found != known_.end())
    {
        return found->second;
    }
    const solver::Result result = reference_.relaxation(lower, upper);
    Leaf leaf{.best = kInfinity, .floor = kInfinity};
    if (optimal(result.termination))
    {
        leaf.best = reference_.problem.sense() * result.objective;
        leaf.floor = reference_.dual(result, lower, upper);
    }
    else if (!empty(result.termination))
    {
        ADD_FAILURE() << "relaxation ended " << name_of(result.termination);
    }
    known_.emplace(std::move(key), leaf);
    return leaf;
}

Mixed drawn(Engine &engine)
{
    const std::size_t integers = 2 + pick(engine, kMostIntegers);
    const std::size_t continuous_columns = pick(engine, kMostContinuous);
    const std::size_t columns = integers + continuous_columns;
    Mixed mixed;
    for (std::size_t j = 0; j < integers; ++j)
    {
        const Real below = step(engine);
        const Real above = step(engine);
        mixed.columns.push_back(integer(0.0 - below, above));
    }
    for (std::size_t j = 0; j < continuous_columns; ++j)
    {
        mixed.columns.push_back(continuous(-kSpan, kSpan));
    }
    mixed.linear = drawn_values(engine, columns, -kSpan, kSpan);
    mixed.squares = drawn_values(engine, columns, 0.1, kReach);
    const std::size_t rows = pick(engine, kMostRows);
    for (std::size_t i = 0; i < rows; ++i)
    {
        mixed.rows.push_back({.linear = drawn_values(engine, columns, -1.0, 1.0),
                              .squares = {},
                              .lower = -kInfinity,
                              .upper = between(engine, 0.0, kSpan)});
    }
    return mixed;
}

void add_equality(Engine &engine, Mixed &mixed)
{
    const std::vector<Real> linear = drawn_values(engine, mixed.columns.size(), -1.0, 1.0);
    Real side = 0.0;
    for (std::size_t j = 0; j < mixed.columns.size(); ++j)
    {
        side += linear[j] * inside(engine, mixed.columns[j]);
    }
    mixed.rows.push_back({.linear = linear, .squares = {}, .lower = side, .upper = side});
}

void add_free(Engine &engine, Mixed &mixed)
{
    mixed.columns.push_back(continuous(-kInfinity, kInfinity));
    mixed.linear.push_back(between(engine, -kSpan, kSpan));
    mixed.squares.push_back(between(engine, 0.1, kReach));
    for (Mixed::Row &row : mixed.rows)
    {
        row.linear.push_back(between(engine, -1.0, 1.0));
    }
}

void add_curves(Engine &engine, Mixed &mixed)
{
    for (Variable &column : mixed.columns)
    {
        if (column.kind == VariableKind::Continuous)
        {
            column = integer(-1.0, 1.0);
        }
    }
    for (Mixed::Row &row : mixed.rows)
    {
        row.squares = drawn_values(engine, mixed.columns.size(), -1.0, 1.0);
    }
}

void expect_feasible(const Tolerances &tolerances, const Mixed &mixed, std::span<const Real> x)
{
    ASSERT_EQ(x.size(), mixed.columns.size());
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        const Variable &column = mixed.columns[j];
        EXPECT_TRUE(holds(column.kind, x[j], tolerances));
        if (column.kind != VariableKind::Continuous)
        {
            EXPECT_TRUE(identical(x[j], std::round(x[j])));
        }
        EXPECT_TRUE(tolerances.satisfies(x[j], column.lower, column.upper, Band{}));
    }
    for (const Mixed::Row &row : mixed.rows)
    {
        const Real value = row_value(row, x);
        EXPECT_TRUE(tolerances.satisfies(value, row.lower, row.upper, Band{}));
    }
}

void expect_accepted(Rig &rig, const Mixed &mixed, std::span<const Real> x, Real found)
{
    expect_feasible(rig.tolerances, mixed, x);
    EXPECT_TRUE(identical(found, rig.problem.objective(x)));
}

}
