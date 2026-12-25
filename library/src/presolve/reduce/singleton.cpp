#include "presolve/reduce/singleton.hpp"

#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/bounds/derive.hpp"
#include "presolve/bounds/edges.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"
#include "presolve/statuses.hpp"

#include <algorithm>
#include <optional>
#include <span>

namespace biyos::presolve
{

using basis::Status;

namespace
{

struct Single
{
    Index row;
    Index column;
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

Range used_of(const Box &box, Index column) noexcept
{
    return {.lower = bound_at(box, column, Side::Lower),
            .upper = bound_at(box, column, Side::Upper)};
}

void give(const Matrix &matrix, const Step &step, const Multipliers &multipliers) noexcept
{
    const Real z = multipliers.bounds[to_size(step.column)];
    transfer(matrix, step.row, z / coefficient_of(matrix, step.row, step.column), multipliers);
}

Index other_of(const Origins &origins, Index row) noexcept
{
    const Index other = origins.lower.row == row ? origins.upper.row : origins.lower.row;
    return other == row ? kNone : other;
}

Conflict conflict_of(const Single &single, const Column &column, Outcome outcome) noexcept
{
    return {.family = Family::Constraint,
            .index = single.row,
            .other = other_of(column.origins, single.row),
            .cause = outcome == Outcome::Crossed ? Cause::Bound : Cause::Doubt,
            .column = single.column,
            .origins = column.origins};
}

void bound(Reduction &reduction,
           const Single &single,
           const Candidates &candidates,
           const Tolerances &tolerances,
           Queue &changes)
{
    Matrix &matrix = reduction.matrix;
    const Index k = single.column;
    Column column = matrix.column(k);
    if (confine(column.extent, candidates))
    {
        matrix.confine(k, column.extent);
    }
    const Outcome outcome = tighten(column, candidates, single.row, tolerances);
    switch (outcome)
    {
    case Outcome::Same:
        break;
    case Outcome::Crossed:
    case Outcome::Refused:
        reduction.conflict = conflict_of(single, column, outcome);
        break;
    case Outcome::Narrowed:
        matrix.narrow_column(k, column.bounds.band, column.edges);
        break;
    case Outcome::Tightened:
        matrix.tighten_column(k, column.bounds, column.origins, column.edges);
        changes.columns.push_back(k);
        break;
    }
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
                            .shift = {.value = 0.0, .noise = 0.0},
                            .chained = chained_of(matrix, row, tolerances),
                            .spread = spread_of(matrix, row, tolerances),
                            .bounds = matrix.row(row).bounds};
    return Single{.row = row, .column = entry.index, .relation = relation};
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
        bound(reduction, *single, *candidates, tolerances_, changes);
        if (reduction.conflict)
        {
            return;
        }
        matrix.remove(i);
        reduction.steps.push_back({.row = i, .column = single->column});
    }
}

void Singleton::do_undo(const Matrix &matrix,
                        const Step &step,
                        const Box &box,
                        const Multipliers &multipliers) const noexcept
{
    const std::optional<Side> side = binding(multipliers.bounds[to_size(step.column)]);
    if (side && owns(matrix.column(step.column), *side, step, box))
    {
        give(matrix, step, multipliers);
    }
}

void Singleton::do_undo_basis(const Matrix &matrix,
                              const Step &step,
                              const Box &box,
                              const Vertex &vertex) const noexcept
{
    const auto &[multipliers, statuses] = vertex;
    const Index j = step.column;
    const Column &column = matrix.column(j);
    Status &status = statuses.columns[to_size(j)];
    Status &removed = statuses.rows[to_size(step.row)];
    removed = Status::Basic;
    const std::optional<Side> side =
        active_side(status, used_of(box, j), multipliers.bounds[to_size(j)]);
    if (!side)
    {
        return;
    }
    if (!owns(column, *side, step, box))
    {
        status = resting(*side, column.box);
        return;
    }
    status = Status::Basic;
    removed =
        resting(side_of(*side, coefficient_of(matrix, step.row, j)), matrix.row(step.row).box);
    give(matrix, step, multipliers);
}

void Singleton::do_forward(const Matrix &matrix,
                           const Step &step,
                           const Multipliers &multipliers) const noexcept
{
    drop(matrix, step.row, multipliers);
}

void Singleton::do_forward_basis(const Matrix &matrix,
                                 const Step &step,
                                 const Statuses &statuses) const noexcept
{
    const Tie tie{.row = step.row,
                  .box = matrix.row(step.row).box,
                  .origins = matrix.column(step.column).origins,
                  .factor = coefficient_of(matrix, step.row, step.column)};
    absorb(statuses.rows[to_size(step.row)], statuses.columns[to_size(step.column)], tie);
}

}
