#include "presolve/proof.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/bounds/derive.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduction.hpp"

#include <algorithm>
#include <optional>

namespace biyos::presolve
{

namespace
{

bool rests(const Matrix &matrix, Index row) noexcept
{
    if (derived(matrix.row(row)))
    {
        return false;
    }
    for (const Entry &entry : matrix.row_entries(row))
    {
        const Column &column = matrix.column(entry.index);
        if (column.booked && derived(column))
        {
            return false;
        }
    }
    return true;
}

bool rests(const Matrix &matrix, const Origin &origin) noexcept
{
    return origin.row == kNone || rests(matrix, origin.row);
}

bool misses(const Matrix &matrix, Index row, const Tolerances &tolerances) noexcept
{
    const std::optional<Noisy> constant = constant_of(matrix, row);
    if (!constant)
    {
        return false;
    }
    const Real noise = constant->noise + chained_of(matrix, row, tolerances);
    const Noisy activity{.value = constant->value, .noise = noise};
    const auto beyond = [&](Side side)
    { return conflicts(side, bound_of(matrix.row(row), side, tolerances), activity); };
    return std::ranges::any_of(kSides, beyond);
}

}

bool proves(const Matrix &matrix, const Conflict &conflict, const Tolerances &tolerances) noexcept
{
    const Index row = conflict.index;
    const Origins &origins = conflict.origins;
    switch (conflict.cause)
    {
    case Cause::Doubt:
        return false;
    case Cause::Constant:
        return rests(matrix, row) && misses(matrix, row, tolerances);
    case Cause::Bound:
        return rests(matrix, origins.lower) && rests(matrix, origins.upper);
    }
    return false;
}

}
