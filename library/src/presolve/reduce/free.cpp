#include "presolve/reduce/free.hpp"

#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"
#include "presolve/statuses.hpp"

namespace biyos::presolve
{

using basis::nearest;
using basis::Status;

namespace
{

bool droppable(const Row &row) noexcept
{
    return row.kept && !bounded(row.bounds.lower) && !bounded(row.bounds.upper);
}

}

void Free::do_reduce(const Queue &queue, Reduction &reduction, Queue &)
{
    Matrix &matrix = reduction.matrix;
    for (const Index i : queue.rows)
    {
        if (droppable(matrix.row(i)))
        {
            matrix.remove(i);
            reduction.steps.push_back({.row = i});
        }
    }
}

void Free::do_undo(const Matrix &matrix,
                   const Step &step,
                   const Box &,
                   const Multipliers &multipliers) const noexcept
{
    drop(matrix, step.row, multipliers);
}

void Free::do_undo_basis(const Matrix &matrix,
                         const Step &step,
                         const Box &,
                         const Vertex &vertex) const noexcept
{
    drop(matrix, step.row, vertex.multipliers);
    vertex.statuses.rows[to_size(step.row)] = Status::Basic;
}

void Free::do_forward(const Matrix &matrix,
                      const Step &step,
                      const Multipliers &multipliers) const noexcept
{
    drop(matrix, step.row, multipliers);
}

void Free::do_forward_basis(const Matrix &matrix,
                            const Step &step,
                            const Statuses &statuses) const noexcept
{
    Status &slack = statuses.rows[to_size(step.row)];
    if (slack == Status::Basic)
    {
        return;
    }
    slack = Status::Basic;
    for (const Entry &entry : matrix.row_entries(step.row))
    {
        Status &status = statuses.columns[to_size(entry.index)];
        if (status == Status::Basic)
        {
            const Bounds &bounds = matrix.column(entry.index).bounds;
            status = nearest(bounds.lower, bounds.upper, 0.0);
        }
    }
}

}
