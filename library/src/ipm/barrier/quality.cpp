#include "ipm/barrier/quality.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/step/step.hpp"
#include "linalg/vector/blend.hpp"
#include "linalg/vector/norm.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <tuple>

namespace biyos::ipm
{

namespace
{

constexpr Real kGolden = 2.0 - std::numbers::phi;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

struct Trial
{
    Real exponent;
    Real sigma;
    Real value;
};

struct Bracket
{
    Real lower;
    Trial best;
    Real upper;
};

Real squared(Real value) noexcept
{
    return value * value;
}

bool before(const Trial &a, const Trial &b) noexcept
{
    return std::tie(a.value, a.sigma) < std::tie(b.value, b.sigma);
}

Trial tried(Quality::Score &score, Real exponent, Adaptive::Range range) noexcept
{
    const Real sigma = std::clamp(std::exp(exponent), range.lowest, range.highest);
    const Real value = score.at(sigma);
    return {.exponent = exponent,
            .sigma = sigma,
            .value = std::isfinite(value) ? value : kInfinity};
}

Real grid_point(Real low, Real spacing, Index k) noexcept
{
    return low + static_cast<Real>(k) * spacing;
}

Adaptive::Range bounded(Adaptive::Range range) noexcept
{
    return {.lowest = (std::max)(range.lowest, kTiniest),
            .highest = (std::min)(range.highest, kLargest)};
}

Bracket gridded(Quality::Score &score, Adaptive::Range range) noexcept
{
    const Real low = std::log(range.lowest);
    const Real spacing = (std::log(range.highest) - low) / static_cast<Real>(Quality::kGrid - 1);
    Trial best = tried(score, low, range);
    Index chosen = 0;
    for (Index k = 1; k < Quality::kGrid; ++k)
    {
        const Trial trial = tried(score, grid_point(low, spacing, k), range);
        if (before(trial, best))
        {
            best = trial;
            chosen = k;
        }
    }
    const Index below = (std::max)(chosen - 1, Index{0});
    const Index above = (std::min)(chosen + 1, Quality::kGrid - 1);
    return {.lower = grid_point(low, spacing, below),
            .best = best,
            .upper = grid_point(low, spacing, above)};
}

Bracket rightwards(Quality::Score &score, const Bracket &bracket, Adaptive::Range range) noexcept
{
    const Real exponent = bracket.best.exponent;
    const Trial trial = tried(score, exponent + kGolden * (bracket.upper - exponent), range);
    if (before(trial, bracket.best))
    {
        return {.lower = exponent, .best = trial, .upper = bracket.upper};
    }
    return {.lower = bracket.lower, .best = bracket.best, .upper = trial.exponent};
}

Bracket leftwards(Quality::Score &score, const Bracket &bracket, Adaptive::Range range) noexcept
{
    const Real exponent = bracket.best.exponent;
    const Trial trial = tried(score, exponent - kGolden * (exponent - bracket.lower), range);
    if (before(trial, bracket.best))
    {
        return {.lower = bracket.lower, .best = trial, .upper = exponent};
    }
    return {.lower = trial.exponent, .best = bracket.best, .upper = bracket.upper};
}

Bracket narrowed(Quality::Score &score, const Bracket &bracket, Adaptive::Range range) noexcept
{
    const Real exponent = bracket.best.exponent;
    if (bracket.upper - exponent >= exponent - bracket.lower)
    {
        return rightwards(score, bracket, range);
    }
    return leftwards(score, bracket, range);
}

}

void Quality::Score::prepare(const Blocks &blocks)
{
    const std::size_t size = to_size(blocks.size());
    blocks_ = &blocks;
    affine_du_.assign(size, 0.0);
    centred_du_.assign(size, 0.0);
    du_.assign(size, 0.0);
    dw_.assign(size, 0.0);
    u_.assign(size, 0.0);
    w_.assign(size, 0.0);
    gaps_.assign(size, 0.0);
}

void Quality::Score::aim(const Subproblem &subproblem,
                         const Iterate &affine,
                         const Iterate &centred) noexcept
{
    subproblem_ = subproblem;
    blocks_->apply(affine.x, affine.s, affine_du_);
    blocks_->apply(centred.x, centred.s, centred_du_);
    affine_dw_ = affine.w;
    centred_dw_ = centred.w;
}

Real Quality::Score::at(Real sigma) noexcept
{
    linalg::blend(affine_du_, centred_du_, sigma, du_);
    linalg::blend(affine_dw_, centred_dw_, sigma, dw_);
    const Lengths lengths = longest(*blocks_, subproblem_.u, du_, subproblem_.w, dw_, kFraction);
    advance(subproblem_.u, du_, lengths.primal, u_);
    advance(subproblem_.w, dw_, lengths.dual, w_);
    blocks_->gaps(u_, w_, 0.0, gaps_);
    const Real complementarity = linalg::infinity_norm(gaps_) / subproblem_.scale;
    const Real dual = squared((1.0 - lengths.dual) * subproblem_.stationarity);
    const Real primal = squared((1.0 - lengths.primal) * subproblem_.primal);
    return dual + primal + squared(complementarity);
}

Quality::Quality(const Settings &settings) : Adaptive(settings) {}

Real Quality::search(Score &score, Range range) noexcept
{
    range = bounded(range);
    Bracket bracket = gridded(score, range);
    if (!std::isfinite(bracket.best.value))
    {
        return kNan;
    }
    for (Index step = 0; step < kSteps; ++step)
    {
        bracket = narrowed(score, bracket, range);
    }
    return bracket.best.sigma;
}

void Quality::do_prepare(const Blocks &blocks)
{
    score_.prepare(blocks);
}

Real Quality::centering(Real average, const Subproblem &subproblem, Probe &probe)
{
    const Iterate &affine = probe.direction(0.0);
    const Iterate &centred = probe.direction(average);
    score_.aim(subproblem, affine, centred);
    return search(score_, range(average, subproblem));
}

}
