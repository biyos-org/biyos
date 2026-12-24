#include "presolve/bounds/derive.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/bounds/edges.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/matrix.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>

namespace biyos::presolve
{

namespace
{

constexpr Real kRoundings = 2.0;
constexpr Real kOutward = 4.0;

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

Real slack_of(const Bounds &bounds, Side side, const Tolerances &tolerances) noexcept
{
    const Tolerances::Range accepted = tolerances.accepted(bounds.lower, bounds.upper, bounds.band);
    return side == Side::Lower ? bounds.lower - accepted.lower : accepted.upper - bounds.upper;
}

Real outward_of(Real width, Real difference, Real scale) noexcept
{
    return (width + kOutward * kEpsilon * (std::abs(difference) + width)) / scale;
}

Side side_of(Side row_side, Real coefficient) noexcept
{
    return coefficient > 0.0 ? row_side : opposite(row_side);
}

std::optional<Candidate> candidate_of(const Relation &relation,
                                      Side row_side,
                                      const Tolerances &tolerances) noexcept
{
    const Real bound = bound_at(relation.bounds, row_side);
    const Real coefficient = relation.coefficient;
    const Noisy shift = relation.shift;
    const Real difference = bound - relation.constant.value;
    const Real scale = std::abs(coefficient);
    const Real value = difference / coefficient + shift.value;
    const Real added = (std::min)(kEpsilon * std::abs(value), std::abs(shift.value));
    const Real allowance = tolerances.allowance(bound, relation.bounds.band);
    const Real unit = kRoundings * kEpsilon;
    const Real moved = scale * (shift.noise + added);
    const Real rounding =
        relation.constant.noise + (unit * std::abs(difference) + unit * allowance) + moved;
    const Real doubt = rounding + relation.mismatch;
    const Real slack = slack_of(relation.bounds, row_side, tolerances);
    const Real width = slack + relation.constant.noise + relation.spread;
    const Derived derived{.value = value,
                          .rounding = rounding / scale,
                          .reach = reach_of(allowance, relation.chained, doubt, scale),
                          .outward = outward_of(width, difference, scale)};
    const bool finite = std::isfinite(derived.value) && std::isfinite(derived.reach.full);
    if (!finite || derived.reach.radius < doubt / scale)
    {
        return std::nullopt;
    }
    return Candidate{.side = side_of(row_side, coefficient), .derived = derived};
}

Outcome pin(Limits &limits, Real value) noexcept
{
    if (!inside(limits, value))
    {
        return Outcome::Refused;
    }
    limits.bounds.lower = value;
    limits.bounds.upper = value;
    return Outcome::Tightened;
}

Outcome tighten_side(Limits &limits,
                     const Candidate &candidate,
                     Index from,
                     const Tolerances &tolerances) noexcept
{
    const Side side = candidate.side;
    const Derived &derived = candidate.derived;
    const Noisy rounded{.value = derived.value, .noise = derived.rounding};
    if (!tighter(side, rounded, bound_at(limits.bounds, side)))
    {
        return Outcome::Same;
    }
    const Noisy other = bound_of(limits, opposite(side), tolerances);
    origin_at(limits.origins, side) = {.row = from, .reach = derived.reach.full};
    if (const std::optional<Real> value = meet(side, derived, other))
    {
        return pin(limits, *value);
    }
    if (conflicts(side, {.value = derived.value, .noise = derived.reach.full}, other))
    {
        return Outcome::Crossed;
    }
    bound_at(limits.bounds, side) = derived.value;
    return Outcome::Tightened;
}

Outcome tighten_sides(Limits &limits,
                      const Candidates &candidates,
                      Index from,
                      const Tolerances &tolerances) noexcept
{
    Outcome outcome = Outcome::Same;
    for (const std::optional<Candidate> &candidate : candidates)
    {
        if (!candidate)
        {
            continue;
        }
        const Outcome side = tighten_side(limits, *candidate, from, tolerances);
        if (stops(side))
        {
            return side;
        }
        if (side == Outcome::Tightened)
        {
            outcome = side;
        }
    }
    return outcome;
}

void narrow(Limits &limits, const Tolerances &tolerances) noexcept
{
    if (narrower(limits, tolerances))
    {
        limits.bounds.band = band_within(limits, tolerances);
    }
}

}

Noisy bound_of(const Limits &limits, Side side, const Tolerances &tolerances) noexcept
{
    const Real bound = bound_at(limits.bounds, side);
    const Origin &origin = origin_at(limits.origins, side);
    if (origin.row == kNone)
    {
        return given_of(bound, limits.own, tolerances);
    }
    return {.value = bound, .noise = origin.reach};
}

std::optional<Noisy> constant_of(const Matrix &matrix, Index row) noexcept
{
    const Real constant = matrix.row(row).constant;
    Real value = constant;
    Real size = std::abs(constant);
    Real summands = 0.0;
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

Real spread_of(const Matrix &matrix, Index row, const Tolerances &tolerances) noexcept
{
    Real spread = 0.0;
    Real summands = 0.0;
    for (const Entry &entry : matrix.row_entries(row))
    {
        const Column &column = matrix.column(entry.index);
        if (column.booked)
        {
            spread += std::abs(entry.coefficient) * farthest(column, value_of(column), tolerances);
            summands += 1.0;
        }
    }
    return spread + summands * kEpsilon * spread;
}

Reach reach_of(Real allowance, Real chained, Real rounding, Real scale) noexcept
{
    const Real own = (allowance + rounding) / scale;
    const Real radius = (std::max)(0.0, allowance - rounding) / scale;
    return {.full = own + chained / scale, .radius = radius};
}

Noisy given_of(Real bound, Band own, const Tolerances &tolerances) noexcept
{
    return {.value = bound, .noise = tolerances.allowance(bound, own)};
}

bool tighter(Side side, Noisy derived, Real bound) noexcept
{
    return beyond(side, derived, {.value = bound, .noise = 0.0});
}

std::optional<Candidates> candidates_of(const Relation &relation,
                                        const Tolerances &tolerances) noexcept
{
    Candidates candidates;
    for (std::size_t k = 0; k < kSides.size(); ++k)
    {
        if (!bounded(bound_at(relation.bounds, kSides[k])))
        {
            continue;
        }
        candidates[k] = candidate_of(relation, kSides[k], tolerances);
        if (!candidates[k])
        {
            return std::nullopt;
        }
    }
    return candidates;
}

std::optional<Real> meet(Side side, Derived derived, Noisy opposite) noexcept
{
    const Noisy reached{.value = derived.value, .noise = derived.reach.full};
    const Noisy rounded{.value = derived.value, .noise = derived.rounding};
    const Noisy gap{.value = opposite.value, .noise = 0.0};
    if (beyond(side, reached, opposite) || beyond(side, gap, rounded))
    {
        return std::nullopt;
    }
    const Real radius = derived.reach.radius;
    return std::clamp(opposite.value, derived.value - radius, derived.value + radius);
}

bool conflicts(Side side, Noisy derived, Noisy opposite) noexcept
{
    return beyond(side, derived, opposite);
}

bool stops(Outcome outcome) noexcept
{
    return outcome == Outcome::Crossed || outcome == Outcome::Refused;
}

Outcome tighten(Limits &limits,
                const Candidates &candidates,
                Index from,
                const Tolerances &tolerances) noexcept
{
    const bool moved = accept(limits.edges, candidates);
    const Outcome outcome = tighten_sides(limits, candidates, from, tolerances);
    if (outcome == Outcome::Tightened)
    {
        limits.bounds.band = band_within(limits, tolerances);
    }
    if (outcome == Outcome::Same && moved)
    {
        narrow(limits, tolerances);
        return Outcome::Narrowed;
    }
    return outcome;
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
