#include "presolve/reduce/singleton.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/derive.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>

namespace biyos::presolve
{

namespace
{

constexpr Real kRoundings = 2.0;
constexpr std::array kSides{Side::Lower, Side::Upper};

struct Single
{
    Index row;
    Entry entry;
    Noisy constant;
    Real chained;
    Bounds bounds;
};

struct Candidate
{
    Side side;
    Real bound;
    Real rounding;
    Derived derived;
};

using Candidates = std::array<std::optional<Candidate>, kSides.size()>;

enum class Outcome
{
    Same,
    Tightened,
    Crossed,
};

bool singleton(const Row &row) noexcept
{
    return row.kept && row.affine && row.live == 1;
}

Entry live_entry(const Matrix &matrix, Index row) noexcept
{
    for (const Entry &entry : matrix.row_entries(row))
    {
        if (!matrix.column(entry.index).booked)
        {
            return entry;
        }
    }
    return {.index = kNone, .coefficient = 0.0};
}

Real coefficient_of(const Matrix &matrix, Index row, Index column) noexcept
{
    const std::span<const Entry> entries = matrix.row_entries(row);
    return std::ranges::find(entries, column, &Entry::index)->coefficient;
}

bool owns(const Column &column, Side side, const Step &step, const Box &box) noexcept
{
    const bool derived = origin_at(column.origins, side).row == step.row;
    return derived && kept(bound_at(box, step.column, side), bound_at(column.bounds, side));
}

Side column_side(Side row_side, Real coefficient) noexcept
{
    return coefficient > 0.0 ? row_side : opposite(row_side);
}

std::optional<Candidate> candidate_of(const Single &single,
                                      Side row_side,
                                      const Tolerances &tolerances) noexcept
{
    const Real bound = bound_at(single.bounds, row_side);
    const Real coefficient = single.entry.coefficient;
    const Real difference = bound - single.constant.value;
    const Real scale = std::abs(coefficient);
    const Real rounding = single.constant.noise + kRoundings * kEpsilon * std::abs(difference);
    const Real allowance = tolerances.allowance(bound, single.bounds.band);
    const Reach reach = reach_of(allowance, single.chained, rounding, scale);
    const Real value = difference / coefficient;
    if (!std::isfinite(value) || !std::isfinite(reach.full))
    {
        return std::nullopt;
    }
    return Candidate{.side = column_side(row_side, coefficient),
                     .bound = bound,
                     .rounding = rounding / scale,
                     .derived = {.value = value, .reach = reach}};
}

std::optional<Candidates> candidates_of(const Single &single, const Tolerances &tolerances)
{
    Candidates candidates;
    for (std::size_t k = 0; k < kSides.size(); ++k)
    {
        if (!bounded(bound_at(single.bounds, kSides[k])))
        {
            continue;
        }
        candidates[k] = candidate_of(single, kSides[k], tolerances);
        if (!candidates[k])
        {
            return std::nullopt;
        }
    }
    return candidates;
}

Outcome tighten(Column &column, const Candidate &candidate, Index row, const Tolerances &tolerances)
{
    const Side side = candidate.side;
    const Derived &derived = candidate.derived;
    const Noisy rounded{.value = derived.value, .noise = candidate.rounding};
    if (!tighter(side, rounded, bound_at(column.bounds, side)))
    {
        return Outcome::Same;
    }
    const Noisy other = bound_of(column, opposite(side), tolerances);
    origin_at(column.origins, side) = {.row = row, .reach = derived.reach.full};
    if (const std::optional<Real> value = meet(derived, other))
    {
        column.bounds.lower = *value;
        column.bounds.upper = *value;
        return Outcome::Tightened;
    }
    if (conflicts(side, {.value = derived.value, .noise = derived.reach.full}, other))
    {
        return Outcome::Crossed;
    }
    bound_at(column.bounds, side) = derived.value;
    return Outcome::Tightened;
}

Outcome bound(Matrix &matrix,
              const Single &single,
              const Candidates &candidates,
              const Tolerances &tolerances,
              Queue &changes)
{
    const Index k = single.entry.index;
    Column column = matrix.column(k);
    const Bounds &given = column.bounds;
    std::array<Source, 4> sources{
        Source{.bound = given.lower, .own = given.band, .scale = 1.0},
        Source{.bound = given.upper, .own = given.band, .scale = 1.0},
    };
    std::size_t used = 2;
    Real floor = 0.0;
    for (const std::optional<Candidate> &candidate : candidates)
    {
        if (!candidate)
        {
            continue;
        }
        const Outcome outcome = tighten(column, *candidate, single.row, tolerances);
        if (outcome == Outcome::Crossed)
        {
            return outcome;
        }
        if (outcome == Outcome::Tightened)
        {
            const Real scale = std::abs(single.entry.coefficient);
            sources[used++] = {.bound = candidate->bound,
                               .own = single.bounds.band,
                               .scale = scale};
            floor = (std::max)(floor, candidate->rounding);
        }
    }
    if (used == 2)
    {
        return Outcome::Same;
    }
    column.bounds.band = tightest_of(std::span(sources).first(used), floor, tolerances);
    matrix.tighten(k, column.bounds, column.origins);
    changes.columns.push_back(k);
    return Outcome::Tightened;
}

std::optional<Single> single_of(const Matrix &matrix, Index row, const Tolerances &tolerances)
{
    if (!singleton(matrix.row(row)))
    {
        return std::nullopt;
    }
    const Entry entry = live_entry(matrix, row);
    const Bounds &bounds = matrix.column(entry.index).bounds;
    const std::optional<Noisy> constant = constant_of(matrix, row);
    if (pinned(bounds.lower, bounds.upper) || !constant)
    {
        return std::nullopt;
    }
    return Single{.row = row,
                  .entry = entry,
                  .constant = *constant,
                  .chained = chained_of(matrix, row, tolerances),
                  .bounds = matrix.row(row).bounds};
}

}

Singleton::Singleton(const Tolerances &tolerances) : tolerances_(tolerances) {}

void Singleton::do_reduce(const Queue &queue, Reduction &reduction, Queue &changes)
{
    Matrix &matrix = reduction.matrix;
    for (const Index i : queue.rows)
    {
        const std::optional<Single> single = single_of(matrix, i, tolerances_);
        if (!single)
        {
            continue;
        }
        const std::optional<Candidates> candidates = candidates_of(*single, tolerances_);
        if (!candidates)
        {
            continue;
        }
        if (bound(matrix, *single, *candidates, tolerances_, changes) == Outcome::Crossed)
        {
            reduction.conflict = Conflict{.family = Family::Constraint, .index = i};
            return;
        }
        matrix.remove(i);
        reduction.steps.push_back({.row = i, .column = single->entry.index});
    }
}

void Singleton::do_undo(const Matrix &matrix,
                        const Step &step,
                        const Box &box,
                        const Multipliers &multipliers) const noexcept
{
    const Real z = multipliers.bounds[to_size(step.column)];
    const Column &column = matrix.column(step.column);
    const bool lower = z > 0.0 && owns(column, Side::Lower, step, box);
    const bool upper = z < 0.0 && owns(column, Side::Upper, step, box);
    if (lower || upper)
    {
        const Real coefficient = coefficient_of(matrix, step.row, step.column);
        transfer(matrix, step.row, z / coefficient, multipliers);
    }
}

void Singleton::do_forward(const Matrix &matrix,
                           const Step &step,
                           const Multipliers &multipliers) const noexcept
{
    drop(matrix, step.row, multipliers);
}

}
