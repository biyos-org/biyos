#include "ipm/saddle/curvature.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/step/step.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/vector/dot.hpp"
#include "linalg/vector/draw.hpp"
#include "linalg/vector/norm.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <vector>

namespace biyos::ipm
{

namespace
{

constexpr Real kSpacing = 0x1p-13;
constexpr Real kInside = 0.5;

void divide(std::span<Real> values, Real by) noexcept
{
    for (Real &value : values)
    {
        value /= by;
    }
}

Real magnitude_of(std::span<const Real> sizes, std::span<const Real> x) noexcept
{
    Real sum = 0.0;
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        sum += sizes[j] * std::abs(x[j]);
    }
    return sum;
}

std::optional<Noisy> proved(Noisy quotient) noexcept
{
    const bool defined = std::isfinite(quotient.value);
    return defined && Tolerances::exceeds({}, quotient) ? std::optional(quotient) : std::nullopt;
}

}

Curvature::Curvature(Form &form,
                     const Blocks &blocks,
                     const Iterate &iterate,
                     Kkt &kkt,
                     int seed,
                     Timing timing)
    : form_(form), blocks_(blocks), iterate_(iterate), kkt_(kkt),
      seed_(static_cast<std::uint64_t>(seed)), timing_(timing), response_(blocks),
      direction_(form.counts(), blocks.size()), sizes_(direction_.x.size()),
      product_(sizes_.size()), u_(to_size(blocks.size())), du_(u_.size()), x_(sizes_.size()),
      ahead_(to_size(form.counts().rows)), behind_(ahead_.size())
{
}

std::optional<Real> Curvature::negative(std::span<const Real> hessian, const Loose &loose)
{
    const Timer timer(timing_.stream, timing_.tree, "ipm", "curvature");
    const linalg::Symmetric matrix(form_.hessian_pattern(), hessian);
    const std::optional<Noisy> found = lowest(matrix);
    if (!found)
    {
        return std::nullopt;
    }
    const std::optional<Noisy> left =
        proved({.value = found->value + bend(loose), .noise = found->noise});
    return left ? std::optional(left->value) : std::nullopt;
}

std::optional<Noisy> Curvature::lowest(const linalg::Symmetric &hessian)
{
    blocks_.select(iterate_.x, iterate_.s, u_);
    draw();
    std::optional<Noisy> lowest;
    for (Index solves = 0; solves < kSolves; ++solves)
    {
        if (!turn())
        {
            return std::nullopt;
        }
        const std::optional<Noisy> before = lowest;
        lowest = proved(quotient(hessian));
        if (before && lowest && lowest->value > kSettled * before->value)
        {
            break;
        }
    }
    return lowest;
}

const Iterate &Curvature::direction() const noexcept
{
    return direction_;
}

Real Curvature::reach() const noexcept
{
    Real reach = 0.0;
    for (std::size_t j = 0; j < direction_.x.size(); ++j)
    {
        const Real share = std::abs(direction_.x[j]) / Tolerances::scale_of(iterate_.x[j]);
        reach = (std::max)(reach, share);
    }
    return reach;
}

void Curvature::draw() noexcept
{
    std::mt19937_64 draws(seed_);
    linalg::draw(draws, direction_.x, 1.0);
    linalg::draw(draws, direction_.s, 1.0);
}

bool Curvature::turn()
{
    std::ranges::fill(direction_.lambda, 0.0);
    kkt_.invert(direction_, timing_);
    const Real length = std::hypot(linalg::two_norm(direction_.x), linalg::two_norm(direction_.s));
    divide(direction_.x, length);
    divide(direction_.s, length);
    return std::isnormal(length);
}

Noisy Curvature::quotient(const linalg::Symmetric &hessian)
{
    const std::vector<Real> &x = direction_.x;
    hessian.apply(x, {.values = product_, .magnitudes = sizes_});
    const Real curve = linalg::dot(product_, x);
    const Real size = magnitude_of(sizes_, x);
    blocks_.apply(x, direction_.s, du_);
    const Real held = response_.bend(u_, iterate_.w, du_);
    const Offset terms = form_.hessian_pattern().entries() + to_offset(du_.size());
    return {.value = curve + held, .noise = Tolerances::rounding(size + held, 0.0, terms)};
}

Real Curvature::spacing() const noexcept
{
    Real length = kSpacing / reach();
    for (std::size_t k = 0; k < u_.size(); ++k)
    {
        const Real move = length * std::abs(du_[k]);
        length = move > kInside * u_[k] ? kInside * u_[k] / std::abs(du_[k]) : length;
    }
    return length;
}

Real Curvature::bend(const Loose &loose)
{
    if (std::ranges::all_of(loose.multipliers, is_zero))
    {
        return 0.0;
    }
    const Real length = spacing();
    advance(iterate_.x, direction_.x, length, x_);
    form_.rows(x_, ahead_, timing_);
    advance(iterate_.x, direction_.x, -length, x_);
    form_.rows(x_, behind_, timing_);
    Real sum = 0.0;
    for (std::size_t i = 0; i < ahead_.size(); ++i)
    {
        const Real bent = ahead_[i] - 2.0 * loose.rows[i] + behind_[i];
        sum += is_zero(loose.multipliers[i]) ? 0.0 : loose.multipliers[i] * std::abs(bent);
    }
    return sum / (length * length);
}

}
