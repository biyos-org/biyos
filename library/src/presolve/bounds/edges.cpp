#include "presolve/bounds/edges.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/matrix.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace biyos::presolve
{

namespace
{

Real &edge_at(Range &range, Side side) noexcept
{
    return side == Side::Lower ? range.lower : range.upper;
}

Real edge_at(const Range &range, Side side) noexcept
{
    return side == Side::Lower ? range.lower : range.upper;
}

Real widened(Side side, Real value, Real width) noexcept
{
    switch (side)
    {
    case Side::Lower:
        return value - width;
    case Side::Upper:
        return value + width;
    }
    return value;
}

Real inset(Side side, Real value, Real edge) noexcept
{
    switch (side)
    {
    case Side::Lower:
        return value - edge;
    case Side::Upper:
        return edge - value;
    }
    return 0.0;
}

bool shift(Range &range, Side side, Real edge) noexcept
{
    Real &current = edge_at(range, side);
    if (inset(side, edge, current) <= 0.0)
    {
        return false;
    }
    current = edge;
    return true;
}

bool accept(Range &edges, const Candidate &candidate) noexcept
{
    const Derived &derived = candidate.derived;
    return shift(edges,
                 candidate.side,
                 widened(candidate.side, derived.value, derived.reach.radius));
}

bool confine(Range &extent, const Candidate &candidate) noexcept
{
    const Derived &derived = candidate.derived;
    const Real edge = widened(candidate.side, derived.value, derived.outward);
    return std::isfinite(edge) && shift(extent, candidate.side, edge);
}

bool shifted(Range &range,
             const Candidates &candidates,
             bool (*step)(Range &, const Candidate &) noexcept) noexcept
{
    bool moved = false;
    for (const std::optional<Candidate> &candidate : candidates)
    {
        if (candidate && step(range, *candidate))
        {
            moved = true;
        }
    }
    return moved;
}

Real room_at(const Limits &limits, Side side, const Tolerances &tolerances) noexcept
{
    const Real bound = bound_at(limits.bounds, side);
    if (!bounded(bound))
    {
        return kInfinity;
    }
    const Real accepted = inset(side, bound, edge_at(limits.edges, side));
    const Real box = edge_at(limits.box, side);
    if (!bounded(box))
    {
        return accepted;
    }
    const Real given = inset(side, bound, box) + tolerances.allowance(box, limits.own);
    return (std::min)(accepted, given);
}

}

bool accept(Range &edges, const Candidates &candidates) noexcept
{
    return shifted(edges, candidates, accept);
}

bool confine(Range &extent, const Candidates &candidates) noexcept
{
    return shifted(extent, candidates, confine);
}

Real farthest(const Column &column, Real value, const Tolerances &tolerances) noexcept
{
    const Tolerances::Range given =
        tolerances.accepted(column.box.lower, column.box.upper, column.own);
    const Real lower = (std::max)(column.extent.lower, given.lower);
    const Real upper = (std::min)(column.extent.upper, given.upper);
    return (std::max)({0.0, value - lower, upper - value});
}

Band band_within(const Limits &limits, const Tolerances &tolerances) noexcept
{
    const Real lower = room_at(limits, Side::Lower, tolerances);
    const Real upper = room_at(limits, Side::Upper, tolerances);
    return {.absolute = (std::max)(0.0, (std::min)(lower, upper)), .relative = 0.0};
}

bool narrower(const Limits &limits, const Tolerances &tolerances) noexcept
{
    for (const Side side : kSides)
    {
        const Real bound = bound_at(limits.bounds, side);
        const Real room = room_at(limits, side, tolerances);
        if (bounded(bound) && room < tolerances.allowance(bound, limits.bounds.band))
        {
            return true;
        }
    }
    return false;
}

bool inside(const Limits &limits, Real value) noexcept
{
    const Real lower = (std::max)(limits.edges.lower, limits.box.lower);
    const Real upper = (std::min)(limits.edges.upper, limits.box.upper);
    return lower <= value && value <= upper;
}

}
