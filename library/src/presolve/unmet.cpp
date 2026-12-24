#include "presolve/unmet.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "model/model.hpp"
#include "presolve/bounds/derive.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduction.hpp"

#include <algorithm>
#include <optional>

namespace biyos::presolve
{

namespace
{

bool derived(const Limits &limits) noexcept
{
    const Origins &origins = limits.origins;
    const Band &band = limits.bounds.band;
    const bool narrowed = !identical(band.absolute, limits.own.absolute) ||
                          !identical(band.relative, limits.own.relative);
    return narrowed || origins.lower.row != kNone || origins.upper.row != kNone;
}

bool altered(const Matrix &matrix, Index row) noexcept
{
    if (derived(matrix.row(row)))
    {
        return true;
    }
    for (const Entry &entry : matrix.row_entries(row))
    {
        if (derived(matrix.column(entry.index)))
        {
            return true;
        }
    }
    return false;
}

Range range_of(const Matrix &matrix,
               Index row,
               Real constant,
               const Tolerances &tolerances) noexcept
{
    Range range{.lower = constant, .upper = constant};
    for (const Entry &entry : matrix.row_entries(row))
    {
        const Column &column = matrix.column(entry.index);
        if (column.booked)
        {
            continue;
        }
        const Bounds &bounds = column.bounds;
        const auto [lower, upper] = tolerances.accepted(bounds.lower, bounds.upper, bounds.band);
        const Real first = entry.coefficient * lower;
        const Real last = entry.coefficient * upper;
        range.lower += (std::min)(first, last);
        range.upper += (std::max)(first, last);
    }
    return range;
}

bool meets(const Matrix &matrix, Index i, const Tolerances &tolerances) noexcept
{
    const std::optional<Noisy> constant = constant_of(matrix, i);
    if (!constant)
    {
        return true;
    }
    const Bounds &bounds = matrix.row(i).bounds;
    const Range range = range_of(matrix, i, constant->value, tolerances);
    return tolerances.satisfies_lower(range.upper, bounds.lower, bounds.band) &&
           tolerances.satisfies_upper(range.lower, bounds.upper, bounds.band);
}

}

std::optional<Conflict> unmet(const Matrix &matrix, const Tolerances &tolerances) noexcept
{
    for (Index i = 0; i < matrix.n_rows(); ++i)
    {
        const Row &row = matrix.row(i);
        const bool judged = row.kept && row.affine && altered(matrix, i);
        if (judged && !meets(matrix, i, tolerances))
        {
            return Conflict{.family = Family::Constraint, .index = i};
        }
    }
    return std::nullopt;
}

}
