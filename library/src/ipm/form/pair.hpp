#pragma once

#include "core/numbers.hpp"

#include <span>

namespace biyos::ipm
{

struct Side
{
    Index variable = 0;
    Real sign = 1.0;
    Real bound = 0.0;
};

struct Pair
{
    Side p;
    Side q;
};

inline Real value_of(const Side &side, std::span<const Real> x) noexcept
{
    return side.sign * (x[to_size(side.variable)] - side.bound);
}

inline Real slope_of(const Side &side, std::span<const Real> slopes) noexcept
{
    return side.sign * slopes[to_size(side.variable)];
}

}
