#include "ipm/block/orthant.hpp"

#include "core/numbers.hpp"
#include "core/numeric/lesser.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "ipm/block/block.hpp"
#include "ipm/form/form.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <span>
#include <vector>

namespace biyos::ipm
{

namespace
{

struct Side
{
    std::span<const Index> finite;
    std::span<const Real> bound;
    std::span<const Real> opposite;
    Index shift;
    Real sign;
};

std::array<Side, 4> sides_of(const Form &form) noexcept
{
    const Relaxed &relaxed = form.relaxed();
    const Finite &finite = form.finite();
    const Index n = form.counts().variables;
    return {{{finite.x.lower, relaxed.x.lower, relaxed.x.upper, 0, 1.0},
             {finite.x.upper, relaxed.x.upper, relaxed.x.lower, 0, -1.0},
             {finite.s.lower, relaxed.s.lower, relaxed.s.upper, n, 1.0},
             {finite.s.upper, relaxed.s.upper, relaxed.s.lower, n, -1.0}}};
}

Selection selection_of(const Form &form)
{
    Selection selection;
    for (const Side &side : sides_of(form))
    {
        for (const Index k : side.finite)
        {
            selection.columns.push_back(side.shift + k);
            selection.signs.push_back(side.sign);
            selection.offsets.push_back(side.bound[to_size(k)]);
        }
    }
    return selection;
}

Orthant::Starts starts_of(const Form &form) noexcept
{
    Orthant::Starts starts{};
    const std::array<Side, 4> sides = sides_of(form);
    for (std::size_t k = 0; k < sides.size(); ++k)
    {
        starts[k + 1] = starts[k] + to_index(sides[k].finite.size());
    }
    return starts;
}

std::vector<Real> edges_of(const Form &form, std::size_t size)
{
    const Box &reach = form.relaxed().edges;
    const Finite &finite = form.finite();
    std::vector<Real> edges;
    edges.reserve(size);
    for (const Index j : finite.x.lower)
    {
        edges.push_back(reach.lower[to_size(j)]);
    }
    for (const Index j : finite.x.upper)
    {
        edges.push_back(reach.upper[to_size(j)]);
    }
    edges.resize(edges.size() + finite.s.lower.size(), -kInfinity);
    edges.resize(size, kInfinity);
    return edges;
}

Real entered(Real bound, Real sign, Real floor) noexcept
{
    const Real next = std::nextafter(bound, sign * kInfinity);
    return sign * (std::max)(sign * next, sign * bound + floor);
}

linalg::Pattern diagonal(Index size)
{
    std::vector<Offset> starts(to_size(size) + 1);
    std::iota(starts.begin(), starts.end(), Offset{0});
    std::vector<Index> rows(to_size(size));
    std::iota(rows.begin(), rows.end(), Index{0});
    return {size, std::move(starts), std::move(rows)};
}

bool positive(Real value) noexcept
{
    return value > 0.0;
}

Real boundary(std::span<const Real> v, std::span<const Real> dv, Real fraction) noexcept
{
    Real alpha = kInfinity;
    for (std::size_t k = 0; k < v.size(); ++k)
    {
        if (!(dv[k] >= 0.0))
        {
            alpha = lesser(alpha, -fraction * v[k] / dv[k]);
        }
    }
    return alpha;
}

}

Orthant::Orthant(const Form &form) : Orthant(form, starts_of(form)) {}

Orthant::Orthant(const Form &form, const Starts &starts)
    : Block(selection_of(form), diagonal(starts.back())), starts_(starts),
      edges_(edges_of(form, to_size(starts.back()))), moved_(to_size(starts.back()), false)
{
}

Duals Orthant::duals(std::span<const Real> w) const noexcept
{
    return {.zl = slice_of(w, starts_, 0),
            .zu = slice_of(w, starts_, 1),
            .vl = slice_of(w, starts_, 2),
            .vu = slice_of(w, starts_, 3)};
}

Index Orthant::widen(std::span<Real> x, std::span<const Real> u, Real floor) noexcept
{
    const std::span<Real> bounds = offsets();
    const std::span<const Real> signs = selection().signs;
    Index moved = 0;
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        if (u[k] < floor && !moved_[k])
        {
            const Real wanted = bounds[k] - signs[k] * Tolerances::bound_move(bounds[k]);
            moved_[k] = signs[k] * (wanted - edges_[k]) >= 0.0;
            if (moved_[k])
            {
                bounds[k] = wanted;
                ++moved;
            }
            else
            {
                x[to_size(selection().columns[k])] = entered(bounds[k], signs[k], floor);
            }
        }
    }
    return moved;
}

void Orthant::loosen(const Form &form) noexcept
{
    const std::span<Real> bounds = offsets();
    std::size_t at = 0;
    for (const Side &side : sides_of(form))
    {
        for (const Index k : side.finite)
        {
            const Real bound = side.bound[to_size(k)];
            if (side.sign * (bounds[at] - bound) > 0.0)
            {
                bounds[at] = bound;
                moved_[at] = false;
            }
            ++at;
        }
    }
}

void Orthant::tighten(const Form &form) noexcept
{
    const std::span<Real> bounds = offsets();
    std::size_t at = 0;
    for (const Side &side : sides_of(form))
    {
        for (const Index k : side.finite)
        {
            const Real bound = side.bound[to_size(k)];
            const Real least = side.sign * (bound - bounds[at]);
            if (least > Tolerances::bound_move(bound))
            {
                bounds[at] = bound;
                moved_[at] = false;
            }
            ++at;
        }
    }
}

std::vector<Real> Orthant::least(const Form &form, Real mu) const
{
    std::vector<Real> least;
    least.reserve(to_size(size()));
    for (const Side &side : sides_of(form))
    {
        for (const Index k : side.finite)
        {
            const Real width = side.sign * (side.opposite[to_size(k)] - side.bound[to_size(k)]);
            least.push_back(mu / width);
        }
    }
    return least;
}

std::vector<Index> Orthant::take(std::span<const Real> z,
                                 std::span<const Real> least,
                                 std::span<Real> w) const
{
    const Selection &chosen = selection();
    std::vector<Index> taken;
    for (Index k = starts_[0]; k < starts_[2]; ++k)
    {
        const std::size_t at = to_size(k);
        const Real value = chosen.signs[at] * z[to_size(chosen.columns[at])];
        if (positive(value))
        {
            w[at] = value + least[at];
            taken.push_back(k);
        }
    }
    return taken;
}

Index Orthant::degree() const noexcept
{
    return size();
}

bool Orthant::interior(std::span<const Real> u) const noexcept
{
    return std::ranges::all_of(u, positive);
}

bool Orthant::dual_interior(std::span<const Real> w) const noexcept
{
    return std::ranges::all_of(w, positive);
}

Real Orthant::step(std::span<const Real> u, std::span<const Real> du, Real fraction) const noexcept
{
    return boundary(u, du, fraction);
}

Real Orthant::dual_step(std::span<const Real> w,
                        std::span<const Real> dw,
                        Real fraction) const noexcept
{
    return boundary(w, dw, fraction);
}

Real Orthant::complementarity(std::span<const Real> u, std::span<const Real> w) const noexcept
{
    return std::inner_product(u.begin(), u.end(), w.begin(), 0.0);
}

Real Orthant::centrality(std::span<const Real> u,
                         std::span<const Real> w,
                         Real average) const noexcept
{
    Real least = kInfinity;
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        least = lesser(least, u[k] * w[k]);
    }
    return least / average;
}

Real Orthant::barrier(std::span<const Real> u) const noexcept
{
    Real sum = 0.0;
    for (const Real value : u)
    {
        sum -= std::log(value);
    }
    return sum;
}

Real Orthant::magnitude(std::span<const Real> u) const noexcept
{
    const std::span<const Real> bounds = selection().offsets;
    Real sum = 0.0;
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        const Real largest = std::abs(bounds[k]) + u[k];
        sum += std::abs(std::log(u[k])) + largest / u[k];
    }
    return sum;
}

Real Orthant::slope(std::span<const Real> u, std::span<const Real> du) const noexcept
{
    Real sum = 0.0;
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        sum -= du[k] / u[k];
    }
    return sum;
}

void Orthant::rounding(std::span<const Real> u,
                       std::span<const Real> w,
                       std::span<Real> out) const noexcept
{
    const std::span<const Real> bounds = selection().offsets;
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        const Real largest = std::abs(bounds[k]) + u[k];
        out[k] = Tolerances::roundoff(largest * w[k]);
    }
}

void Orthant::gaps(std::span<const Real> u,
                   std::span<const Real> w,
                   Real mu,
                   std::span<Real> out) const noexcept
{
    for (std::size_t k = 0; k < out.size(); ++k)
    {
        out[k] = u[k] * w[k] - mu;
    }
}

void Orthant::scale(std::span<const Real> u,
                    std::span<const Real> w,
                    std::span<Real> values) const noexcept
{
    for (std::size_t k = 0; k < values.size(); ++k)
    {
        values[k] = w[k] / u[k];
    }
}

void Orthant::right_side(std::span<const Real> u,
                         std::span<const Real> w,
                         Real mu,
                         std::span<Real> out) const noexcept
{
    for (std::size_t k = 0; k < out.size(); ++k)
    {
        out[k] = w[k] - mu / u[k];
    }
}

void Orthant::reset(std::span<const Real> u,
                    Real mu,
                    Real deviation,
                    std::span<Real> w) const noexcept
{
    for (std::size_t k = 0; k < w.size(); ++k)
    {
        w[k] = (std::max)((std::min)(w[k], deviation * mu / u[k]), mu / (deviation * u[k]));
    }
}

}
