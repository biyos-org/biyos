#include "presolve/reduce/duplicate.hpp"

#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/bounds/derive.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"
#include "presolve/parallel.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"
#include "presolve/statuses.hpp"

#include <cmath>
#include <optional>

namespace biyos::presolve
{

using basis::Status;

namespace
{

std::optional<Relation> relation_of(const Matrix &matrix,
                                    const Merge &merge,
                                    const Tolerances &tolerances) noexcept
{
    const std::optional<Noisy> shift = constant_of(matrix, merge.into);
    const std::optional<Noisy> constant = constant_of(matrix, merge.row);
    if (!shift || !constant)
    {
        return std::nullopt;
    }
    const Real ratio = ratio_of(matrix, merge.into, merge.row);
    const Real own = chained_of(matrix, merge.row, tolerances);
    const Real chained = own + std::abs(ratio) * chained_of(matrix, merge.into, tolerances);
    return Relation{.constant = *constant,
                    .coefficient = ratio,
                    .shift = *shift,
                    .chained = chained,
                    .mismatch = merge.mismatch,
                    .bounds = matrix.row(merge.row).bounds};
}

Outcome merge_into(Matrix &matrix,
                   const Merge &merge,
                   const Candidates &candidates,
                   const Tolerances &tolerances,
                   Queue &changes)
{
    Row row = matrix.row(merge.into);
    const Outcome outcome = tighten(row, candidates, merge.row, tolerances);
    switch (outcome)
    {
    case Outcome::Same:
    case Outcome::Crossed:
    case Outcome::Refused:
        break;
    case Outcome::Narrowed:
        matrix.narrow_row(merge.into, row.bounds.band, row.edges);
        break;
    case Outcome::Tightened:
        matrix.tighten_row(merge.into, row.bounds, row.origins, row.edges);
        changes.rows.push_back(merge.into);
        break;
    }
    return outcome;
}

void apply(const Merge &merge, Reduction &reduction, const Tolerances &tolerances, Queue &changes)
{
    Matrix &matrix = reduction.matrix;
    const std::optional<Relation> relation = relation_of(matrix, merge, tolerances);
    if (!relation)
    {
        return;
    }
    const std::optional<Candidates> candidates = candidates_of(*relation, tolerances);
    if (!candidates)
    {
        return;
    }
    const Outcome outcome = merge_into(matrix, merge, *candidates, tolerances, changes);
    if (outcome == Outcome::Crossed)
    {
        reduction.conflict =
            Conflict{.family = Family::Constraint, .index = merge.row, .other = merge.into};
    }
    if (stops(outcome))
    {
        return;
    }
    matrix.remove(merge.row);
    reduction.steps.push_back({.row = merge.row, .into = merge.into});
}

bool owns(const Row &into, Side side, const Step &step) noexcept
{
    return origin_at(into.origins, side).row == step.row;
}

void give(const Matrix &matrix, const Step &step, const Multipliers &multipliers) noexcept
{
    const Real lambda = multipliers.rows[to_size(step.into)];
    transfer(matrix, step.into, -lambda, multipliers);
    transfer(matrix, step.row, lambda / ratio_of(matrix, step.into, step.row), multipliers);
}

}

Duplicate::Duplicate(const Tolerances &tolerances) : tolerances_(tolerances) {}

void Duplicate::do_reduce(const Queue &queue, Reduction &reduction, Queue &changes)
{
    for (const Merge &merge : merges_of(reduction.matrix, queue.rows, tolerances_))
    {
        if (reduction.conflict)
        {
            return;
        }
        apply(merge, reduction, tolerances_, changes);
    }
}

void Duplicate::do_undo(const Matrix &matrix,
                        const Step &step,
                        const Box &,
                        const Multipliers &multipliers) const noexcept
{
    const std::optional<Side> side = binding(multipliers.rows[to_size(step.into)]);
    if (side && owns(matrix.row(step.into), *side, step))
    {
        give(matrix, step, multipliers);
    }
}

void Duplicate::do_undo_basis(const Matrix &matrix,
                              const Step &step,
                              const Box &,
                              const Vertex &vertex) const noexcept
{
    const auto &[multipliers, statuses] = vertex;
    const Row &into = matrix.row(step.into);
    const Range sides{.lower = into.bounds.lower, .upper = into.bounds.upper};
    Status &status = statuses.rows[to_size(step.into)];
    Status &removed = statuses.rows[to_size(step.row)];
    removed = Status::Basic;
    const std::optional<Side> side =
        active_side(status, sides, multipliers.rows[to_size(step.into)]);
    if (!side)
    {
        return;
    }
    if (!owns(into, *side, step))
    {
        status = resting(*side, into.box);
        return;
    }
    const Real ratio = ratio_of(matrix, step.into, step.row);
    status = Status::Basic;
    removed = resting(side_of(*side, ratio), matrix.row(step.row).box);
    give(matrix, step, multipliers);
}

void Duplicate::do_forward(const Matrix &matrix,
                           const Step &step,
                           const Multipliers &multipliers) const noexcept
{
    const Real lambda = multipliers.rows[to_size(step.row)];
    transfer(matrix, step.row, -lambda, multipliers);
    transfer(matrix, step.into, ratio_of(matrix, step.into, step.row) * lambda, multipliers);
}

void Duplicate::do_forward_basis(const Matrix &matrix,
                                 const Step &step,
                                 const Statuses &statuses) const noexcept
{
    const Tie tie{.row = step.row,
                  .box = matrix.row(step.row).box,
                  .origins = matrix.row(step.into).origins,
                  .factor = ratio_of(matrix, step.into, step.row)};
    absorb(statuses.rows[to_size(step.row)], statuses.rows[to_size(step.into)], tie);
}

}
