#include "presolve/reduce/fixed.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"

namespace biyos::presolve
{

void Fixed::do_reduce(const Queue &queue, Reduction &reduction, Queue &changes)
{
    Matrix &rows = reduction.rows;
    for (const Index j : queue.columns)
    {
        const Column &column = rows.column(j);
        if (column.booked || !pinned(column.bounds.lower, column.bounds.upper))
        {
            continue;
        }
        rows.book(j);
        reduction.steps.push_back({.column = j});
        for (const Entry &entry : rows.column_entries(j))
        {
            changes.rows.push_back(entry.index);
        }
    }
}

void Fixed::do_undo(const Matrix &, const Step &, const Multipliers &) const noexcept {}

void Fixed::do_forward(const Matrix &, const Step &, const Multipliers &) const noexcept {}

}
