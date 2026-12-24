#include "presolve/reduce/singleton.hpp"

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

#include <algorithm>
#include <optional>
#include <span>

namespace biyos::presolve
{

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

Outcome bound(Matrix &matrix,
              const Single &single,
              const Candidates &candidates,
              const Tolerances &tolerances,
              Queue &changes)
{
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
    case Outcome::Crossed:
    case Outcome::Refused:
        break;
    case Outcome::Narrowed:
        matrix.narrow_column(k, column.bounds.band, column.edges);
        break;
    case Outcome::Tightened:
        matrix.tighten_column(k, column.bounds, column.origins, column.edges);
        changes.columns.push_back(k);
        break;
    }
    return outcome;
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
        if (stops(bound(matrix, *single, *candidates, tolerances_, changes)))
        {
            reduction.conflict = Conflict{.family = Family::Constraint, .index = i};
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
