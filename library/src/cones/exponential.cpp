#include "cones/exponential.hpp"

#include "cones/cone.hpp"
#include "cones/wide.hpp"
#include "core/numbers.hpp"
#include "core/numeric/larger.hpp"
#include "core/numeric/lesser.hpp"
#include "core/numeric/limits.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <span>

namespace biyos::cones
{

namespace
{

using Wides = std::array<Wide, 3>;

constexpr Triple kCentre{1.0, 1.0, -1.0};
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr int kRounds = 4;

struct Form
{
    Real ratio;
    Real gap;
    Real share;
};

template <typename Number = Real>
std::array<Number, 3> mapped(const Matrix &map, std::span<const Real> t) noexcept
{
    std::array<Number, 3> out;
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        out[i] = Number(map[i][0]) * t[0] + Number(map[i][1]) * t[1] + Number(map[i][2]) * t[2];
    }
    return out;
}

Wides moved(const Wides &v, const Wides &e, const Wide &alpha) noexcept
{
    return {v[0] + alpha * e[0], v[1] + alpha * e[1], v[2] + alpha * e[2]};
}

Wide dot(const Wides &a, const Wides &b) noexcept
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

Real log_ratio(const Wide &above, const Wide &below) noexcept
{
    return log_of(above / below);
}

template <typename Number> Number gap_of(const std::array<Number, 3> &t, Real ratio) noexcept
{
    return t[1] * ratio - t[2];
}

Form form_of(const Triple &t) noexcept
{
    const Real ratio = log_ratio(t[0], t[1]);
    const Real gap = gap_of(t, ratio);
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

Wide chord_power(const Wides &t, Real flat) noexcept
{
    const Wide top = larger(0.0, t[0]);
    if (t[1] > 0.0)
    {
        return larger(lesser(flat, t[2] / t[1]), log_ratio(top, t[1]));
    }
    return t[2] > 0.0 ? larger(flat, 1.0 + log_ratio(top, t[2])) : flat;
}

Wide newton_power(const Wides &t, Real flat) noexcept
{
    return t[0] > 0.0 && t[1] > 0.0 ? log_ratio(t[0], t[1]) : chord_power(t, flat);
}

Wide cut(const Wides &v, const Wides &e, const Wide &gap, const Wide &power) noexcept
{
    const Real steep = power.value();
    const Wide decay = exp_of(-std::abs(steep));
    const Wide first = steep > 0.0 ? decay : 1.0;
    const Wide scale = steep > 0.0 ? 1.0 : decay;
    const Wides normal{first, (power - 1.0) * scale, -scale};
    return dot(normal, v) / larger(dot(normal, e), gap * scale);
}

Wide level_of(const Wides &v, const Wides &e) noexcept
{
    const Real flat = log_ratio(e[0], e[1]);
    const Wide gap = gap_of(e, flat);
    Wide level = lesser(lesser(0.0, v[0] / e[0]), v[1] / e[1]);
    Wide power = chord_power(moved(v, e, -level), flat);
    Wide previous = kInfinity;
    while (level < previous)
    {
        previous = level;
        level = lesser(level, cut(v, e, gap, power));
        power = newton_power(moved(v, e, -level), flat);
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
    const Wides v = mapped<Wide>(frame_.primal, u);
    const Wides e{kCentre[0], kCentre[1], kCentre[2]};
    return (0.0 - level_of(v, e)).value();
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
                           std::span<Real> scratch) const noexcept
{
    if (!interior(u, scratch))
    {
        return kNan;
    }
    const Wides e = mapped<Wide>(frame_.primal, u);
    const Wides v = mapped<Wide>(frame_.primal, du);
    return (1.0 / (0.0 - level_of(v, e))).value();
}

}
