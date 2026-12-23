#include "harness.hpp"

#include "cones/cone.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "points.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace biyos::test
{

namespace
{

constexpr std::size_t kGuard = 8;
constexpr Real kSentinel = 7.0;

Reals unset(std::size_t size)
{
    return Reals(size, std::nan(""));
}

bool untouched(Real value)
{
    return std::bit_cast<std::uint64_t>(value) == std::bit_cast<std::uint64_t>(kSentinel);
}

std::size_t square(std::span<const Real> u)
{
    return u.size() * u.size();
}

}

Harness::Harness(const Shape &shape)
    : cone_(cones::make(shape.kind, shape.dimension)),
      scratch_(to_size(cone_->scratch_size()) + kGuard, kSentinel)
{
}

const cones::Cone &Harness::cone() const noexcept
{
    return *cone_;
}

bool Harness::interior(std::span<const Real> u)
{
    return cone_->interior(u, scratch());
}

Real Harness::barrier(std::span<const Real> u)
{
    return cone_->barrier(u, scratch());
}

Reals Harness::gradient(std::span<const Real> u)
{
    Reals g = unset(u.size());
    cone_->gradient(u, g, scratch());
    return g;
}

Reals Harness::hessian(std::span<const Real> u)
{
    Reals h = unset(square(u));
    cone_->hessian(u, h, scratch());
    return h;
}

Reals Harness::inverse_hessian(std::span<const Real> u)
{
    Reals h = unset(square(u));
    cone_->inverse_hessian(u, h, scratch());
    return h;
}

Reals Harness::axis()
{
    Reals e = unset(to_size(cone_->dimension()));
    cone_->axis(e);
    return e;
}

Real Harness::margin(std::span<const Real> u)
{
    return cone_->margin(u, scratch());
}

Real Harness::step(std::span<const Real> u, std::span<const Real> du, Real fraction)
{
    return cone_->step(u, du, fraction, scratch());
}

Reals Harness::conjugate(std::span<const Real> w)
{
    Reals u = unset(w.size());
    cone_->conjugate(w, u, scratch());
    return u;
}

bool Harness::guarded() const
{
    const std::span<const Real> guard = std::span(scratch_).last(kGuard);
    return std::ranges::all_of(guard, untouched);
}

std::span<Real> Harness::scratch() noexcept
{
    const std::span<Real> used = std::span(scratch_).first(to_size(cone_->scratch_size()));
    std::ranges::fill(used, std::nan(""));
    return used;
}

std::string label(const Shape &shape)
{
    return "kind " + text_of(static_cast<int>(shape.kind)) + " dimension " +
           text_of(shape.dimension);
}

Shape dual_of(const Shape &shape)
{
    return Shape{.kind = cones::dual(shape.kind), .dimension = shape.dimension};
}

Reals unit(Index dimension, Index k)
{
    Reals e(to_size(dimension), 0.0);
    e[to_size(k)] = 1.0;
    return e;
}

Reals negated(std::span<const Real> v)
{
    Reals out(v.size());
    for (std::size_t k = 0; k < v.size(); ++k)
    {
        out[k] = -v[k];
    }
    return out;
}

}
