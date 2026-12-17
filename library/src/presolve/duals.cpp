#include "presolve/duals.hpp"

#include "core/numbers.hpp"
#include "presolve/matrix.hpp"

namespace biyos::presolve
{

void transfer(const Matrix &rows, Index row, Real change, Multipliers multipliers) noexcept
{
    multipliers.rows[to_size(row)] += change;
    for (const Entry &entry : rows.row_entries(row))
    {
        multipliers.bounds[to_size(entry.index)] -= entry.coefficient * change;
    }
}

}
