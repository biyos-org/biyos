#include "cones/nonnegative.hpp"

#include "cones/cone.hpp"
#include "core/numbers.hpp"
#include "core/numeric/lesser.hpp"
#include "core/numeric/limits.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::cones
{

Nonnegative::Nonnegative(Index dimension) noexcept : Cone(dimension) {}

Index Nonnegative::degree() const noexcept
{
    return dimension();
}

bool Nonnegative::interior(std::span<const Real> u, std::span<Real>) const noexcept
{
    return std::ranges::all_of(u, [](Real value) { return std::isfinite(value) && value > 0.0; });
}

Real Nonnegative::barrier(std::span<const Real> u, std::span<Real>) const noexcept
{
    Real sum = 0.0;
    for (const Real value : u)
    {
        sum -= std::log(value);
    }
    return sum;
}

void Nonnegative::gradient(std::span<const Real> u,
                           std::span<Real> g,
                           std::span<Real>) const noexcept
{
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        g[k] = -1.0 / u[k];
    }
}

void Nonnegative::hessian(std::span<const Real> u,
                          std::span<Real> h,
                          std::span<Real>) const noexcept
{
    std::ranges::fill(h, 0.0);
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        h[k * u.size() + k] = 1.0 / (u[k] * u[k]);
    }
}

void Nonnegative::inverse_hessian(std::span<const Real> u,
                                  std::span<Real> h,
                                  std::span<Real>) const noexcept
{
    std::ranges::fill(h, 0.0);
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        h[k * u.size() + k] = u[k] * u[k];
    }
}

void Nonnegative::axis(std::span<Real> e) const noexcept
{
    std::ranges::fill(e, 1.0);
}

Real Nonnegative::margin(std::span<const Real> u, std::span<Real>) const noexcept
{
    Real least = 0.0;
    for (const Real value : u)
    {
        least = lesser(least, value);
    }
    return 0.0 - least;
}

void Nonnegative::conjugate(std::span<const Real> w,
                            std::span<Real> u,
                            std::span<Real>) const noexcept
{
    for (std::size_t k = 0; k < w.size(); ++k)
    {
        u[k] = 1.0 / w[k];
    }
}

Real Nonnegative::distance(std::span<const Real> u,
                           std::span<const Real> du,
                           std::span<Real>) const noexcept
{
    Real alpha = kInfinity;
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        if (!(du[k] >= 0.0))
        {
            alpha = lesser(alpha, -u[k] / du[k]);
        }
    }
    return alpha;
}

}
