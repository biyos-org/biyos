#pragma once

#include "core/numbers.hpp"

#include <span>

namespace biyos::linalg
{

struct Backward
{
    Real omega1;
    Real omega2;

    Real worst() const noexcept;
};

struct Terms
{
    std::span<const Real> residual;
    std::span<const Real> magnitude;
    std::span<const Real> b;
    std::span<const Real> norms;
    Real x_norm;
};

Backward backward_of(const Terms &terms) noexcept;

}
