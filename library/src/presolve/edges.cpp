#include "presolve/edges.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "presolve/matrix.hpp"
#include "presolve/side.hpp"

#include <algorithm>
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

bool accept(Range &edges, const Candidate &candidate) noexcept
{
    const Derived &derived = candidate.derived;
    const Real edge = widened(candidate.side, derived.value, derived.reach.radius);
    Real &accepted = edge_at(edges, candidate.side);
    if (inset(candidate.side, edge, accepted) <= 0.0)
    {
        return false;
    }
    accepted = edge;
    return true;
}

Real room_at(const Column &column, Side side, const Tolerances &tolerances) noexcept
{
    const Real bound = bound_at(column.bounds, side);
    if (!bounded(bound))
    {
        return kInfinity;
    }
    const Real accepted = inset(side, bound, edge_at(column.edges, side));
    const Real box = edge_at(column.box, side);
    if (!bounded(box))
    {
        return accepted;
    }
    const Real given = inset(side, bound, box) + tolerances.allowance(box, column.own);
    return (std::min)(accepted, given);
}

}

bool accept(Range &edges, const Candidates &candidates) noexcept
{
    bool moved = false;
    for (const std::optional<Candidate> &candidate : candidates)
    {
        if (candidate && accept(edges, *candidate))
        {
            moved = true;
        }
    }
    return moved;
}

Band band_within(const Column &column, const Tolerances &tolerances) noexcept
{
    const Real lower = room_at(column, Side::Lower, tolerances);
    const Real upper = room_at(column, Side::Upper, tolerances);
    return {.absolute = (std::max)(0.0, (std::min)(lower, upper)), .relative = 0.0};
}

bool narrower(Band band, const Column &column, const Tolerances &tolerances) noexcept
{
    for (const Side side : kSides)
    {
        const Real bound = bound_at(column.bounds, side);
        if (bounded(bound) && band.absolute < tolerances.allowance(bound, column.bounds.band))
        {
            return true;
        }
    }
    return false;
}

bool inside(const Column &column, Real value) noexcept
{
    const Real lower = (std::max)(column.edges.lower, column.box.lower);
    const Real upper = (std::min)(column.edges.upper, column.box.upper);
    return lower <= value && value <= upper;
}

}
