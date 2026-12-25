#include "cones/quadratic.hpp"

#include "cones/cone.hpp"
#include "cones/wide.hpp"
#include "core/numbers.hpp"
#include "core/numeric/exact.hpp"
#include "core/numeric/limits.hpp"
#include "linalg/vector/norm.hpp"

#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::cones
{

namespace
{

Real cosine(Real entry, const Wide &radius) noexcept
{
    return radius > 0.0 ? (entry / radius).value() : 0.0;
}

class Sum
{
  public:
    void add(Real term) noexcept
    {
        lost_ += sum_error(total_, term);
        total_ += term;
    }

    void add_square(Real value) noexcept { add(value * value); }

    Real value() const noexcept { return total_ + lost_; }

  private:
    Real total_ = 0.0;
    Real lost_ = 0.0;
};

Real root(const Split &split, const Slope &slope) noexcept
{
    const Real c = split.lower * split.upper;
    const Wide inner = slope.rise * c + slope.along * split.lower;
    const Wide outer = slope.rise * c - slope.along * split.upper;
    const Wide cross = norm_of(slope.tilt, slope.across) * std::sqrt(c);
    const Wide least = eigenvalue(inner, outer, cross);
    if (!(inner >= 0.0 && outer >= 0.0))
    {
        return (c / -least).value();
    }
    const Wide sum = inner + outer - least;
    return slope.curvature >= 0.0 ? kInfinity : (sum / -slope.curvature).value();
}

}

Wide eigenvalue(const Wide &first, const Wide &second, const Wide &cross) noexcept
{
    const Wide apart = (first - second) / 2.0;
    const Wide half = larger(apart, -apart);
    const Wide excess = cross > 0.0 ? cross / (half + norm_of(half, cross)) * cross : cross;
    return lesser(first, second) - excess;
}

Quadratic::Quadratic(Index dimension, std::size_t heads) noexcept : Cone(dimension), heads_(heads)
{
}

Index Quadratic::degree() const noexcept
{
    return 2;
}

Offset Quadratic::scratch_size() const noexcept
{
    return Offset{2} * dimension();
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

Wide Quadratic::radius(std::span<const Real> u) const noexcept
{
    const std::span<const Real> tail = u.subspan(heads_);
    const Real largest = linalg::infinity_norm(tail);
    if (!(largest < kInfinity))
    {
        return largest;
    }
    const int exponent = Wide(largest).exponent();
    Sum squares;
    for (const Real value : tail)
    {
        squares.add_square(Wide(value).at(exponent));
    }
    return {std::sqrt(squares.value()), exponent};
}

Real Quadratic::distance(std::span<const Real> u,
                         std::span<const Real> du,
                         std::span<Real> scratch) const noexcept
{
    const Extent extent = extent_of(u);
    const auto &[top, rest] = extent;
    const Split relative{.lower = ((top - rest) / top).value(),
                         .upper = ((top + rest) / top).value()};
    return root(relative, slope_of(u, du, extent, scratch));
}

Extent Quadratic::extent_of(std::span<const Real> u) const noexcept
{
    return {.head = head(u), .radius = radius(u)};
}

Split Quadratic::split_of(std::span<const Real> u) const noexcept
{
    const auto [top, rest] = extent_of(u);
    return {.lower = (top - rest).value(), .upper = (top + rest).value()};
}

Slope Quadratic::slope_of(std::span<const Real> u,
                          std::span<const Real> du,
                          const Extent &extent,
                          std::span<Real> scratch) const noexcept
{
    const auto &[top, rest] = extent;
    const std::size_t last = heads_ - 1;
    const Wide first = Wide(du[0]) / u[0];
    const Wide second = Wide(du[last]) / u[last];
    const Wide size = radius(du) / top;
    const Wide rise = (first + second) / 2.0;
    const int exponent = shared(rise, size);
    const Real pace = rise.at(exponent);
    const std::span<Real> cosines = scratch.first(u.size());
    const std::span<Real> drifts = scratch.last(u.size());
    Sum shadow;
    for (std::size_t k = heads_; k < u.size(); ++k)
    {
        cosines[k] = cosine(u[k], rest);
        drifts[k] = (du[k] / top).at(exponent) - pace * (u[k] / top).value();
        shadow.add(cosines[k] * drifts[k]);
    }
    const Real along = shadow.value();
    Sum squares;
    for (std::size_t k = heads_; k < u.size(); ++k)
    {
        squares.add_square(drifts[k] - along * cosines[k]);
    }
    return {.rise = rise,
            .tilt = (first - second) / 2.0,
            .along = {along, exponent},
            .across = {std::sqrt(squares.value()), exponent},
            .curvature = first * second - size * size};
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
