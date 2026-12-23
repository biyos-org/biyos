#include "presolve/reduce/singleton.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/derive.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"
#include "presolve/side.hpp"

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

struct Single
{
    Index row;
    Entry entry;
    Relation relation;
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
                               .own = single.relation.bounds.band,
                               .scale = scale};
            floor = (std::max)(floor, candidate->derived.rounding);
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
    const Relation relation{.constant = *constant,
                            .coefficient = entry.coefficient,
                            .chained = chained_of(matrix, row, tolerances),
                            .bounds = matrix.row(row).bounds};
    return Single{.row = row, .entry = entry, .relation = relation};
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
        const std::optional<Candidates> candidates = candidates_of(single->relation, tolerances_);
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
