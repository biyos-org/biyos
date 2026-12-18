#include "presolve/reduce/empty.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/derive.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"

#include <optional>

namespace biyos::presolve
{

namespace
{

bool droppable(const Row &row) noexcept
{
    return row.kept && row.affine && row.live == 0;
}

bool outside(Noisy activity, Noisy lower, Noisy upper) noexcept
{
    return conflicts(Side::Lower, activity, upper) || conflicts(Side::Upper, activity, lower);
}

void drop(const Matrix &matrix, const Step &step, const Multipliers &multipliers) noexcept
{
    transfer(matrix, step.row, -multipliers.rows[to_size(step.row)], multipliers);
}

}

Empty::Empty(const Tolerances &tolerances) : tolerances_(tolerances) {}

void Empty::do_reduce(const Queue &queue, Reduction &reduction, Queue &)
{
    Matrix &matrix = reduction.matrix;
    for (const Index i : queue.rows)
    {
        const Row &row = matrix.row(i);
        if (!droppable(row))
        {
            continue;
        }
        const std::optional<Noisy> constant = constant_of(matrix, i);
        if (!constant)
        {
            continue;
        }
        const Real chained = chained_of(matrix, i, tolerances_);
        const Noisy activity{
            .value = constant->value,
            .noise = reach_of(0.0, chained, constant->noise, 1.0).full,
        };
        const Noisy lower = given_of(row.bounds.lower, row.bounds.band, tolerances_);
        const Noisy upper = given_of(row.bounds.upper, row.bounds.band, tolerances_);
        if (outside(activity, lower, upper))
        {
            reduction.conflict = Conflict{.family = Family::Constraint, .index = i};
            return;
        }
        matrix.remove(i);
        reduction.steps.push_back({.row = i});
    }
}

void Empty::do_undo(const Matrix &matrix,
                    const Step &step,
                    const Multipliers &multipliers) const noexcept
{
    drop(matrix, step, multipliers);
}

void Empty::do_forward(const Matrix &matrix,
                       const Step &step,
                       const Multipliers &multipliers) const noexcept
{
    drop(matrix, step, multipliers);
}

}
