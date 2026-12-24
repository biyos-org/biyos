#include "presolve/unmet.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "model/model.hpp"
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

std::optional<Side> missed(const Matrix &matrix, Index i, const Tolerances &tolerances) noexcept
{
    const std::optional<Noisy> constant = constant_of(matrix, i);
    if (!constant)
    {
        return std::nullopt;
    }
    const Bounds &bounds = matrix.row(i).bounds;
    const Range range = range_of(matrix, i, constant->value, tolerances);
    if (!tolerances.satisfies_lower(range.upper, bounds.lower, bounds.band))
    {
        return Side::Lower;
    }
    if (!tolerances.satisfies_upper(range.lower, bounds.upper, bounds.band))
    {
        return Side::Upper;
    }
    return std::nullopt;
}

Index source_of(const Matrix &matrix, Index i, Side side) noexcept
{
    const Index from = origin_at(matrix.row(i).origins, side).row;
    return from == kNone ? i : from;
}

}

std::optional<Conflict> unmet(const Matrix &matrix, const Tolerances &tolerances) noexcept
{
    for (Index i = 0; i < matrix.n_rows(); ++i)
    {
        const Row &row = matrix.row(i);
        if (!row.kept || !row.affine || !altered(matrix, i))
        {
            continue;
        }
        if (const std::optional<Side> side = missed(matrix, i, tolerances))
        {
            return Conflict{.family = Family::Constraint, .index = source_of(matrix, i, *side)};
        }
    }
    return std::nullopt;
}

}
