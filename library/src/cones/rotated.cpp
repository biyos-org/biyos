#include "cones/rotated.hpp"

#include "cones/quadratic.hpp"
#include "cones/wide.hpp"
#include "core/numbers.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

namespace biyos::cones
{

namespace
{

using std::numbers::sqrt2;

}

Rotated::Rotated(Index dimension) noexcept : Quadratic(dimension, 2) {}

void Rotated::axis(std::span<Real> e) const noexcept
{
    std::ranges::fill(e, 0.0);
    e[0] = 1.0 / sqrt2;
    e[1] = 1.0 / sqrt2;
}

Real Rotated::margin(std::span<const Real> u, std::span<Real>) const noexcept
{
    const Wide first = Wide(sqrt2) * u[0];
    const Wide second = Wide(sqrt2) * u[1];
    return (0.0 - lesser(0.0, eigenvalue(first, second, radius(u)))).value();
}

Wide Rotated::head(std::span<const Real> u) const noexcept
{
    return Wide(sqrt2) * (Wide(std::sqrt(u[0])) * std::sqrt(u[1]));
}

}
