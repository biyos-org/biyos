#include "presolve/duals.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/matrix.hpp"

#include <optional>
#include <span>

namespace biyos::presolve
{

Real bound_at(const Box &box, Index column, Side side) noexcept
{
    const std::span<const Real> values = side == Side::Lower ? box.lower : box.upper;
    return values[to_size(column)];
}

bool kept(Real used, Real presolved) noexcept
{
    return identical(used, presolved);
}

std::optional<Side> binding(Real multiplier) noexcept
{
    if (multiplier > 0.0)
    {
        return Side::Lower;
    }
    if (multiplier < 0.0)
    {
        return Side::Upper;
    }
    return std::nullopt;
}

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
