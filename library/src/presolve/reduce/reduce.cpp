#include "presolve/reduce/reduce.hpp"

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

void Presolver::forward(const Matrix &matrix,
                        const Step &step,
                        const Multipliers &multipliers) const noexcept
{
    do_forward(matrix, step, multipliers);
}

}
