#include "cones/exponential.hpp"

#include "cones/cone.hpp"
#include "cones/exponent.hpp"
#include "core/numbers.hpp"
#include "core/numeric/larger.hpp"
#include "core/numeric/lesser.hpp"
#include "core/numeric/limits.hpp"
#include "linalg/vector/norm.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <span>

namespace biyos::cones
{

namespace
{

constexpr Triple kCentre{1.0, 1.0, -1.0};
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kSteepest = 700.0;
constexpr int kRounds = 4;

struct Form
{
    Real ratio;
    Real gap;
    Real share;
};

Triple mapped(const Matrix &map, std::span<const Real> t) noexcept
{
    Triple out;
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        out[i] = map[i][0] * t[0] + map[i][1] * t[1] + map[i][2] * t[2];
    }
    return out;
}

Triple shifted(std::span<const Real> t, int shift) noexcept
{
    return {std::ldexp(t[0], shift), std::ldexp(t[1], shift), std::ldexp(t[2], shift)};
}

Triple moved(const Triple &v, const Triple &e, Real alpha) noexcept
{
    return {v[0] + alpha * e[0], v[1] + alpha * e[1], v[2] + alpha * e[2]};
}

Real dot(const Triple &a, const Triple &b) noexcept
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

Real log_ratio(Real above, Real below) noexcept
{
    const Real quotient = above / below;
    return std::isnormal(quotient) ? std::log(quotient) : std::log(above) - std::log(below);
}

Form form_of(const Triple &t) noexcept
{
    const Real ratio = log_ratio(t[0], t[1]);
    const Real gap = t[1] * ratio - t[2];
    const Real share = t[1] / gap;
    const bool finite = gap < kInfinity && share < kInfinity;
    const bool inside = t[0] > 0.0 && t[1] > 0.0 && gap > 0.0 && finite;
    return {.ratio = ratio, .gap = inside ? gap : kNan, .share = share};
}

void add_square(const Matrix &map, const Triple &row, std::span<Real> h) noexcept
{
    const Triple image = mapped(map, row);
    for (std::size_t i = 0; i < image.size(); ++i)
    {
        for (std::size_t j = 0; j < image.size(); ++j)
        {
            h[i * image.size() + j] += image[i] * image[j];
        }
    }
}

Real capped(Real power) noexcept
{
    return std::clamp(power, -kSteepest, kSteepest);
}

Real chord_power(const Triple &t) noexcept
{
    if (t[2] >= kSteepest * t[1])
    {
        return kSteepest;
    }
    return t[2] <= -kSteepest * t[1] ? -kSteepest : t[2] / t[1];
}

Real newton_power(const Triple &t) noexcept
{
    if (!(t[1] > 0.0))
    {
        return kSteepest;
    }
    return t[0] > 0.0 ? capped(log_ratio(t[0], t[1])) : -kSteepest;
}

Real cut(const Triple &v, const Triple &e, Real gap, Real power) noexcept
{
    const Triple normal{std::exp(-power), power - 1.0, -1.0};
    return dot(normal, v) / larger(dot(normal, e), gap);
}

Real level_of(const Triple &v, const Triple &e) noexcept
{
    const Real gap = form_of(e).gap;
    Real level = lesser(lesser(0.0, v[0] / e[0]), v[1] / e[1]);
    Real power = chord_power(moved(v, e, -level));
    Real previous = kInfinity;
    while (level < previous)
    {
        previous = level;
        level = lesser(level, cut(v, e, gap, power));
        power = newton_power(moved(v, e, -level));
    }
    return level;
}

Real root_of(Real depth) noexcept
{
    Real root = depth / 2.0;
    for (int round = 0; round < kRounds; ++round)
    {
        root += (depth - root - std::log1p(root)) * ((1.0 + root) / (2.0 + root));
    }
    return root;
}

}

Exponential::Exponential(Index dimension, const Frame &frame) noexcept
    : Cone(dimension), frame_(frame)
{
}

Index Exponential::degree() const noexcept
{
    return 3;
}

bool Exponential::interior(std::span<const Real> u, std::span<Real>) const noexcept
{
    return form_of(mapped(frame_.primal, u)).gap > 0.0;
}

Real Exponential::barrier(std::span<const Real> u, std::span<Real>) const noexcept
{
    const Triple t = mapped(frame_.primal, u);
    return -std::log(form_of(t).gap) - std::log(t[0]) - std::log(t[1]);
}

void Exponential::gradient(std::span<const Real> u,
                           std::span<Real> g,
                           std::span<Real>) const noexcept
{
    const Triple t = mapped(frame_.primal, u);
    const Form form = form_of(t);
    const Triple slope{-(1.0 + form.share) / t[0],
                       -(1.0 + (form.ratio - 1.0) * form.share) / t[1],
                       1.0 / form.gap};
    std::ranges::copy(mapped(frame_.primal, slope), g.begin());
}

void Exponential::hessian(std::span<const Real> u,
                          std::span<Real> h,
                          std::span<Real>) const noexcept
{
    const Triple t = mapped(frame_.primal, u);
    const Form form = form_of(t);
    const Real root = std::sqrt(form.share);
    const Triple slope{form.share / t[0], (form.ratio - 1.0) / form.gap, -1.0 / form.gap};
    std::ranges::fill(h, 0.0);
    add_square(frame_.primal, slope, h);
    add_square(frame_.primal, {root / t[0], -root / t[1], 0.0}, h);
    add_square(frame_.primal, {1.0 / t[0], 0.0, 0.0}, h);
    add_square(frame_.primal, {0.0, 1.0 / t[1], 0.0}, h);
}

void Exponential::inverse_hessian(std::span<const Real> u,
                                  std::span<Real> h,
                                  std::span<Real>) const noexcept
{
    const Triple t = mapped(frame_.primal, u);
    const Form form = form_of(t);
    const Real half = 1.0 / std::numbers::sqrt2;
    const Real lean = half / std::sqrt(1.0 + 2.0 * form.share);
    const Triple ray{half * t[0], half * t[1], half * t[1] * form.ratio};
    const Triple across{lean * t[0], -lean * t[1], lean * t[1] * (2.0 - form.ratio)};
    std::ranges::fill(h, 0.0);
    add_square(frame_.back, ray, h);
    add_square(frame_.back, across, h);
    add_square(frame_.back, {0.0, 0.0, form.gap}, h);
}

void Exponential::axis(std::span<Real> e) const noexcept
{
    std::ranges::copy(mapped(frame_.back, kCentre), e.begin());
}

Real Exponential::margin(std::span<const Real> u, std::span<Real>) const noexcept
{
    const int shift = exponent_of(linalg::infinity_norm(u));
    const Triple v = mapped(frame_.primal, shifted(u, -shift));
    return std::ldexp(0.0 - level_of(v, kCentre), shift);
}

void Exponential::conjugate(std::span<const Real> w,
                            std::span<Real> u,
                            std::span<Real>) const noexcept
{
    const Triple t = mapped(frame_.dual, w);
    const Real gap = form_of(t).gap;
    const Real depth = lesser(kLargest, gap / t[1]);
    const Real root = root_of(depth);
    const Real size = gap * (root / depth);
    const Triple point{(1.0 + 1.0 / root) / t[0], 1.0 / size, -(2.0 + t[2] / size) / t[1]};
    std::ranges::copy(mapped(frame_.back, point), u.begin());
}

Real Exponential::distance(std::span<const Real> u,
                           std::span<const Real> du,
                           std::span<Real>) const noexcept
{
    const int from = exponent_of(linalg::infinity_norm(u));
    const int along = exponent_of(linalg::infinity_norm(du));
    const Triple e = mapped(frame_.primal, shifted(u, -from));
    const Triple v = mapped(frame_.primal, shifted(du, -along));
    return 1.0 / std::ldexp(0.0 - level_of(v, e), along - from);
}

}
