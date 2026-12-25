#include "presolve/bounds/side.hpp"

#include "core/numbers.hpp"
#include "presolve/matrix.hpp"

namespace biyos::presolve
{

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

Side side_of(Side side, Real factor) noexcept
{
    return factor > 0.0 ? side : opposite(side);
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

}
