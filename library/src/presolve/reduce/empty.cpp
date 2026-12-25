#include "presolve/reduce/empty.hpp"

#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/bounds/derive.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"
#include "presolve/statuses.hpp"

#include <optional>

namespace biyos::presolve
{

using basis::Status;

namespace
{

bool droppable(const Row &row) noexcept
{
    return row.kept && row.affine && row.live == 0;
}

bool accepts(const Bounds &bounds, Real activity, const Tolerances &tolerances) noexcept
{
    return tolerances.satisfies(activity, bounds.lower, bounds.upper, bounds.band);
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
        if (!accepts(row.bounds, constant->value, tolerances_))
        {
            reduction.conflict =
                Conflict{.family = Family::Constraint, .index = i, .cause = Cause::Constant};
            return;
        }
        matrix.remove(i);
        reduction.steps.push_back({.row = i});
    }
}

void Empty::do_undo(const Matrix &matrix,
                    const Step &step,
                    const Box &,
                    const Multipliers &multipliers) const noexcept
{
    drop(matrix, step.row, multipliers);
}

void Empty::do_undo_basis(const Matrix &matrix,
                          const Step &step,
                          const Box &,
                          const Vertex &vertex) const noexcept
{
    drop(matrix, step.row, vertex.multipliers);
    vertex.statuses.rows[to_size(step.row)] = Status::Basic;
}

void Empty::do_forward(const Matrix &matrix,
                       const Step &step,
                       const Multipliers &multipliers) const noexcept
{
    drop(matrix, step.row, multipliers);
}

void Empty::do_forward_basis(const Matrix &,
                             const Step &step,
                             const Statuses &statuses) const noexcept
{
    statuses.rows[to_size(step.row)] = Status::Basic;
}

}
