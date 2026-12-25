#include "simplex/dual/sides.hpp"

#include "core/numeric/limits.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace biyos::simplex::dual
{

using basis::Status;

namespace
{

Status sided(Status side) noexcept
{
    return side == Status::Upper ? Status::Upper : Status::Lower;
}

}

Status seated(Kind kind, Status side, Real d) noexcept
{
    switch (kind)
    {
    case Kind::Fixed:
    case Kind::Lower:
        return Status::Lower;
    case Kind::Upper:
        return Status::Upper;
    case Kind::Free:
        return Status::Zero;
    case Kind::Boxed:
        break;
    }
    if (d > 0.0)
    {
        return Status::Lower;
    }
    return d < 0.0 ? Status::Upper : sided(side);
}

Kind held(Kind kind, Status side) noexcept
{
    if (kind != Kind::Boxed)
    {
        return kind;
    }
    return side == Status::Upper ? Kind::Upper : Kind::Lower;
}

Real violation(Kind kind, Real d) noexcept
{
    switch (kind)
    {
    case Kind::Fixed:
    case Kind::Boxed:
        return 0.0;
    case Kind::Lower:
        return (std::max)(0.0, -d);
    case Kind::Upper:
        return (std::max)(0.0, d);
    case Kind::Free:
        return std::abs(d);
    }
    return 0.0;
}

Real value_at(const Bounds &bounds, Index variable, Status side) noexcept
{
    switch (side)
    {
    case Status::Lower:
        return bounds.lower[to_size(variable)];
    case Status::Upper:
        return bounds.upper[to_size(variable)];
    case Status::Zero:
    case Status::Basic:
        return 0.0;
    }
    return 0.0;
}

Sides::Sides(Index variables)
    : lower_(to_size(variables), 0.0), upper_(to_size(variables), 0.0),
      rooms_(to_size(variables), 0.0), widths_(to_size(variables), kInfinity)
{
}

void Sides::seat(const Bounds &bounds, Index variable, Status side, Real room) noexcept
{
    const std::size_t j = to_size(variable);
    const Kind kind = held(kind_of(bounds.lower[j], bounds.upper[j]), side);
    const bool below = kind == Kind::Upper || kind == Kind::Fixed;
    const bool above = kind == Kind::Lower || kind == Kind::Fixed;
    lower_[j] = below ? -kInfinity : 0.0;
    upper_[j] = above ? kInfinity : 0.0;
    rooms_[j] = room;
    widths_[j] = kind == Kind::Free ? kInfinity : bounds.upper[j] - bounds.lower[j];
}

Limits Sides::limits() const noexcept
{
    return {.lower = lower_, .upper = upper_, .allowances = rooms_, .widths = widths_};
}

}
