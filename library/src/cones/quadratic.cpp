#include "cones/quadratic.hpp"

#include "cones/cone.hpp"
#include "core/numbers.hpp"
#include "core/numeric/lesser.hpp"
#include "core/numeric/limits.hpp"
#include "linalg/vector/norm.hpp"

#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::cones
{

namespace
{

int exponent_of(Real size) noexcept
{
    return size > 0.0 && size < kInfinity ? std::ilogb(size) : 0;
}

Real cosine(Real entry, Real radius) noexcept
{
    return radius > 0.0 ? entry / radius : 0.0;
}

Real root(const Split &split, const Slope &slope) noexcept
{
    const Real rise = (slope.first + slope.last) / 2.0;
    const Real tilt = (slope.first - slope.last) / 2.0;
    const Real c = split.lower * split.upper;
    const Real inner = rise * c + split.lower * slope.along;
    const Real outer = rise * c - split.upper * slope.along;
    const Real cross = std::sqrt(c) * std::hypot(tilt, slope.across);
    const Real least = eigenvalue(inner, outer, cross);
    if (!(inner >= 0.0 && outer >= 0.0))
    {
        return c / -least;
    }
    const Real a = slope.first * slope.last - slope.size * slope.size;
    return a >= 0.0 ? kInfinity : (inner + outer - least) / -a;
}

}

Real eigenvalue(Real first, Real second, Real cross) noexcept
{
    const Real half = std::abs(first - second) / 2.0;
    const Real excess = cross > 0.0 ? cross / (half + std::hypot(half, cross)) * cross : cross;
    return lesser(first, second) - excess;
}

Quadratic::Quadratic(Index dimension, std::size_t heads) noexcept : Cone(dimension), heads_(heads)
{
}

Index Quadratic::degree() const noexcept
{
    return 2;
}

bool Quadratic::interior(std::span<const Real> u, std::span<Real>) const noexcept
{
    const Split split = split_of(u);
    return split.lower > 0.0 && split.upper < kInfinity;
}

Real Quadratic::barrier(std::span<const Real> u, std::span<Real>) const noexcept
{
    const Split split = split_of(u);
    return -std::log(split.lower) - std::log(split.upper);
}

void Quadratic::gradient(std::span<const Real> u,
                         std::span<Real> g,
                         std::span<Real> scratch) const noexcept
{
    conjugate(u, g, scratch);
    for (Real &value : g)
    {
        value = -value;
    }
}

void Quadratic::hessian(std::span<const Real> u, std::span<Real> h, std::span<Real>) const noexcept
{
    const std::size_t n = u.size();
    const Split split = split_of(u);
    const Real scale = 2.0 / split.lower / split.upper;
    for (std::size_t i = 0; i < n; ++i)
    {
        const Real row = sign(i) * u[partner(i)] * scale;
        for (std::size_t j = 0; j < n; ++j)
        {
            h[i * n + j] = row * (sign(j) * u[partner(j)]) * scale;
        }
        h[i * n + partner(i)] -= sign(i) * scale;
    }
}

void Quadratic::inverse_hessian(std::span<const Real> u,
                                std::span<Real> h,
                                std::span<Real>) const noexcept
{
    const std::size_t n = u.size();
    const Split split = split_of(u);
    const Real half = split.lower / 2.0 * split.upper;
    for (std::size_t i = 0; i < n; ++i)
    {
        for (std::size_t j = 0; j < n; ++j)
        {
            h[i * n + j] = u[i] * u[j];
        }
        h[i * n + partner(i)] -= sign(i) * half;
    }
}

void Quadratic::conjugate(std::span<const Real> w,
                          std::span<Real> u,
                          std::span<Real>) const noexcept
{
    const Split split = split_of(w);
    const Real outer = 2.0 / split.lower;
    const Real inner = 1.0 / split.upper;
    for (std::size_t k = 0; k < w.size(); ++k)
    {
        u[k] = sign(k) * w[partner(k)] * inner * outer;
    }
}

Real Quadratic::radius(std::span<const Real> u) const noexcept
{
    return linalg::two_norm(u.subspan(heads_));
}

Real Quadratic::distance(std::span<const Real> u,
                         std::span<const Real> du,
                         std::span<Real>) const noexcept
{
    const Real top = head(u);
    const Split split = split_of(u);
    const Split relative{.lower = split.lower / top, .upper = split.upper / top};
    const int shift = exponent_of(linalg::infinity_norm(du)) - exponent_of(top);
    return std::ldexp(root(relative, slope_of(u, du, shift)), -shift);
}

Split Quadratic::split_of(std::span<const Real> u) const noexcept
{
    const Real top = head(u);
    const Real rest = radius(u);
    return {.lower = top - rest, .upper = top + rest};
}

Slope Quadratic::slope_of(std::span<const Real> u,
                          std::span<const Real> du,
                          int shift) const noexcept
{
    const Real top = head(u);
    const Real rest = radius(u);
    const std::size_t last = heads_ - 1;
    Slope slope{.first = std::ldexp(du[0], -shift) / u[0],
                .last = std::ldexp(du[last], -shift) / u[last],
                .along = 0.0,
                .across = 0.0,
                .size = 0.0};
    const Real rise = (slope.first + slope.last) / 2.0;
    const auto rate = [&](std::size_t k) { return std::ldexp(du[k], -shift) / top; };
    const auto drift = [&](std::size_t k) { return rate(k) - rise * (u[k] / top); };
    for (std::size_t k = heads_; k < u.size(); ++k)
    {
        slope.along += cosine(u[k], rest) * drift(k);
        slope.size = std::hypot(slope.size, rate(k));
    }
    for (std::size_t k = heads_; k < u.size(); ++k)
    {
        slope.across = std::hypot(slope.across, drift(k) - slope.along * cosine(u[k], rest));
    }
    return slope;
}

std::size_t Quadratic::partner(std::size_t k) const noexcept
{
    return k < heads_ ? heads_ - 1 - k : k;
}

Real Quadratic::sign(std::size_t k) const noexcept
{
    return k < heads_ ? 1.0 : -1.0;
}

}
