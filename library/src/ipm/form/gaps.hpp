#pragma once

#include "core/numbers.hpp"

#include <span>

namespace biyos::ipm
{

struct Side
{
    std::span<const Real> point;
    std::span<const Real> bound;
    std::span<const Real> multiplier;
    std::span<const Index> finite;
    Real sign;
};

void gaps(const Side &side, Real mu, std::span<Real> out) noexcept;

}
