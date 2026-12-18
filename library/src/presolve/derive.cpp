#include "presolve/derive.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/matrix.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>

namespace biyos::presolve
{

namespace
{

Real value_of(const Column &column) noexcept
{
    return column.bounds.lower;
}

bool beyond(Side side, Noisy derived, Noisy bound) noexcept
{
    switch (side)
    {
    case Side::Lower:
        return Tolerances::exceeds(derived, bound);
    case Side::Upper:
        return Tolerances::exceeds(bound, derived);
    }
    return false;
}

}

Side opposite(Side side) noexcept
{
    switch (side)
    {
    case Side::Lower:
        return Side::Upper;
    case Side::Upper:
        return Side::Lower;
    }
    return side;
}

Real &bound_at(Bounds &bounds, Side side) noexcept
{
    return side == Side::Lower ? bounds.lower : bounds.upper;
}

Real bound_at(const Bounds &bounds, Side side) noexcept
{
    return side == Side::Lower ? bounds.lower : bounds.upper;
}

Origin &origin_at(Origins &origins, Side side) noexcept
{
    return side == Side::Lower ? origins.lower : origins.upper;
}

const Origin &origin_at(const Origins &origins, Side side) noexcept
{
    return side == Side::Lower ? origins.lower : origins.upper;
}

Noisy bound_of(const Column &column, Side side, const Tolerances &tolerances) noexcept
{
    const Real bound = bound_at(column.bounds, side);
    const Origin &origin = origin_at(column.origins, side);
    if (origin.row == kNone)
    {
        return given_of(bound, column.own, tolerances);
    }
    return {.value = bound, .noise = origin.reach};
}

std::optional<Noisy> constant_of(const Matrix &matrix, Index row) noexcept
{
    const Real constant = matrix.row(row).constant;
    Real value = constant;
    Real size = std::abs(constant);
    Real summands = 1.0;
    for (const Entry &entry : matrix.row_entries(row))
    {
        const Column &column = matrix.column(entry.index);
        if (column.booked)
        {
            const Real term = entry.coefficient * value_of(column);
            value += term;
            size += std::abs(term);
            summands += 1.0;
        }
    }
    const Real noise = summands * kEpsilon * size;
    if (!std::isfinite(noise))
    {
        return std::nullopt;
    }
    return Noisy{.value = value, .noise = noise};
}

Real chained_of(const Matrix &matrix, Index row, const Tolerances &tolerances) noexcept
{
    Real chained = 0.0;
    for (const Entry &entry : matrix.row_entries(row))
    {
        const Column &column = matrix.column(entry.index);
        if (column.booked)
        {
            const Real allowance = tolerances.allowance(value_of(column), column.bounds.band);
            chained += std::abs(entry.coefficient) * allowance;
        }
    }
    return chained;
}

Reach reach_of(Real allowance, Real chained, Real rounding, Real scale) noexcept
{
    const Real own = (allowance + rounding) / scale;
    return {.full = own + chained / scale, .own = own};
}

Noisy given_of(Real bound, Band own, const Tolerances &tolerances) noexcept
{
    return {.value = bound, .noise = tolerances.allowance(bound, own)};
}

bool tighter(Side side, Noisy derived, Real bound) noexcept
{
    return beyond(side, derived, {.value = bound, .noise = 0.0});
}

Band tightest_of(std::span<const Source> sources,
                 Real rounding,
                 const Tolerances &tolerances) noexcept
{
    Real tightest = kInfinity;
    for (const Source &source : sources)
    {
        if (std::isfinite(source.bound))
        {
            const Real allowance = tolerances.allowance(source.bound, source.own);
            tightest = (std::min)(tightest, allowance / source.scale);
        }
    }
    return {.absolute = (std::max)(rounding, tightest), .relative = 0.0};
}

std::optional<Real> meet(Derived derived, Noisy opposite) noexcept
{
    const Noisy side{.value = derived.value, .noise = derived.reach.full};
    if (Tolerances::exceeds(side, opposite) || Tolerances::exceeds(opposite, side))
    {
        return std::nullopt;
    }
    const Real own = derived.reach.own;
    return std::clamp(opposite.value, derived.value - own, derived.value + own);
}

bool conflicts(Side side, Noisy derived, Noisy opposite) noexcept
{
    return beyond(side, derived, opposite);
}

bool admits(const Origins &origins,
            Real value,
            const Bounds &user,
            const Tolerances &tolerances) noexcept
{
    const Real raised = value + origins.upper.reach;
    const Real lowered = value - origins.lower.reach;
    return tolerances.satisfies_lower(raised, user.lower, user.band) &&
           tolerances.satisfies_upper(lowered, user.upper, user.band);
}

}
