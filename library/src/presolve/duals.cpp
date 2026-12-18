#include "presolve/duals.hpp"

#include "core/numbers.hpp"
#include "presolve/matrix.hpp"

namespace biyos::presolve
{

void transfer(const Matrix &matrix, Index row, Real change, Multipliers multipliers) noexcept
{
    multipliers.rows[to_size(row)] += change;
    for (const Entry &entry : matrix.row_entries(row))
    {
        multipliers.bounds[to_size(entry.index)] -= entry.coefficient * change;
    }
}

void drop(const Matrix &matrix, Index row, Multipliers multipliers) noexcept
{
    transfer(matrix, row, -multipliers.rows[to_size(row)], multipliers);
}

}
