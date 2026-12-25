#include "presolve/reduce/fixed.hpp"

#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"
#include "presolve/statuses.hpp"

namespace biyos::presolve
{

using basis::Status;

void Fixed::do_reduce(const Queue &queue, Reduction &reduction, Queue &changes)
{
    Matrix &matrix = reduction.matrix;
    for (const Index j : queue.columns)
    {
        const Column &column = matrix.column(j);
        if (column.booked || !pinned(column.bounds.lower, column.bounds.upper))
        {
            continue;
        }
        matrix.book(j);
        reduction.steps.push_back({.column = j});
        for (const Entry &entry : matrix.column_entries(j))
        {
            changes.rows.push_back(entry.index);
        }
    }
}

void Fixed::do_undo(const Matrix &, const Step &, const Box &, const Multipliers &) const noexcept
{
}

void Fixed::do_undo_basis(const Matrix &matrix,
                          const Step &step,
                          const Box &,
                          const Vertex &vertex) const noexcept
{
    const Range &box = matrix.column(step.column).box;
    Status &status = vertex.statuses.columns[to_size(step.column)];
    if (status != Status::Basic && pinned(box.lower, box.upper))
    {
        status = Status::Lower;
    }
}

void Fixed::do_forward(const Matrix &, const Step &, const Multipliers &) const noexcept {}

void Fixed::do_forward_basis(const Matrix &,
                             const Step &step,
                             const Statuses &statuses) const noexcept
{
    Status &status = statuses.columns[to_size(step.column)];
    if (status == Status::Basic)
    {
        status = Status::Lower;
    }
}

}
