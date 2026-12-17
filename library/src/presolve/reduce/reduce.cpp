#include "presolve/reduce/reduce.hpp"

namespace biyos::presolve
{

void Presolver::reduce(const Queue &queue, Reduction &reduction, Queue &changes)
{
    changes.rows.clear();
    changes.columns.clear();
    do_reduce(queue, reduction, changes);
}

void Presolver::undo(const Rows &rows,
                     const Step &step,
                     const Multipliers &multipliers) const noexcept
{
    do_undo(rows, step, multipliers);
}

void Presolver::forward(const Rows &rows,
                        const Step &step,
                        const Multipliers &multipliers) const noexcept
{
    do_forward(rows, step, multipliers);
}

}
