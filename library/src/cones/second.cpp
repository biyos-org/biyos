#include "cones/second.hpp"

#include "cones/quadratic.hpp"
#include "cones/wide.hpp"
#include "core/numbers.hpp"
#include "core/numeric/lesser.hpp"

#include <algorithm>
#include <span>

namespace biyos::cones
{

SecondOrder::SecondOrder(Index dimension) noexcept : Quadratic(dimension, 1) {}

void SecondOrder::axis(std::span<Real> e) const noexcept
{
    std::ranges::fill(e, 0.0);
    e[0] = 1.0;
}

Real SecondOrder::margin(std::span<const Real> u, std::span<Real>) const noexcept
{
    return 0.0 - lesser(0.0, (u[0] - radius(u)).value());
}

Wide SecondOrder::head(std::span<const Real> u) const noexcept
{
    return u[0];
}

}
