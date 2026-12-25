#include "presolve/reduce/reduce.hpp"

#include "presolve/statuses.hpp"

namespace biyos::presolve
{

void Presolver::reduce(const Queue &queue, Reduction &reduction, Queue &changes)
{
    changes.rows.clear();
    changes.columns.clear();
    do_reduce(queue, reduction, changes);
}

void Presolver::undo(const Matrix &matrix,
                     const Step &step,
                     const Box &box,
                     const Multipliers &multipliers) const noexcept
{
    do_undo(matrix, step, box, multipliers);
}

void Presolver::undo(const Matrix &matrix,
                     const Step &step,
                     const Box &box,
                     const Vertex &vertex) const noexcept
{
    do_undo_basis(matrix, step, box, vertex);
}

void Presolver::forward(const Matrix &matrix,
                        const Step &step,
                        const Multipliers &multipliers) const noexcept
{
    do_forward(matrix, step, multipliers);
}

void Presolver::forward(const Matrix &matrix,
                        const Step &step,
                        const Statuses &statuses) const noexcept
{
    do_forward_basis(matrix, step, statuses);
}

void Presolver::do_undo_basis(const Matrix &matrix,
                              const Step &step,
                              const Box &box,
                              const Vertex &vertex) const noexcept
{
    do_undo(matrix, step, box, vertex.multipliers);
}

void Presolver::do_forward_basis(const Matrix &, const Step &, const Statuses &) const noexcept {}

}
