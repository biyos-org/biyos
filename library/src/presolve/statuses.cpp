#include "presolve/statuses.hpp"

#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "presolve/bounds/side.hpp"
#include "presolve/duals.hpp"
#include "presolve/matrix.hpp"

#include <optional>

namespace biyos::presolve
{

using basis::Status;

namespace
{

std::optional<Side> side_at(Status status) noexcept
{
    switch (status)
    {
    case Status::Lower:
        return Side::Lower;
    case Status::Upper:
        return Side::Upper;
    case Status::Basic:
    case Status::Zero:
        return std::nullopt;
    }
    return std::nullopt;
}

Status status_at(Side side) noexcept
{
    return side == Side::Lower ? Status::Lower : Status::Upper;
}

bool sets(const Tie &tie, Side side) noexcept
{
    return origin_at(tie.origins, side).row == tie.row;
}

Side turned(Side side, const Tie &tie) noexcept
{
    const Side given = side_of(side, tie.factor);
    const Side other = opposite(given);
    const bool either = pinned(tie.box.lower, tie.box.upper);
    return either && !sets(tie, given) && sets(tie, other) ? other : given;
}

Status passed(Status status, const Tie &tie) noexcept
{
    const std::optional<Side> side = side_at(status);
    return side ? status_at(turned(*side, tie)) : status;
}

}

std::optional<Side> active_side(Status status, Range sides, Real multiplier) noexcept
{
    const std::optional<Side> side = side_at(status);
    if (!side || !pinned(sides.lower, sides.upper))
    {
        return side;
    }
    return binding(multiplier).value_or(*side);
}

Status resting(Side side, Range box) noexcept
{
    return pinned(box.lower, box.upper) ? Status::Lower : status_at(side);
}

void absorb(Status &row, Status &record, const Tie &tie) noexcept
{
    if (record == Status::Basic)
    {
        record = passed(row, tie);
    }
    row = Status::Basic;
}

}
