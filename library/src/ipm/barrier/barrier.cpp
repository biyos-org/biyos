#include "ipm/barrier/barrier.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/utils/prepared.hpp"
#include "linalg/vector/norm.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <string_view>

namespace biyos::ipm
{

std::string_view name_of(Mode mode) noexcept
{
    switch (mode)
    {
    case Mode::Free:
        return "free";
    case Mode::Monotone:
        return "monotone";
    }
    return {};
}

void Barrier::prepare(const Blocks &blocks)
{
    blocks_ = &blocks;
    scratch_.assign(to_size(blocks.size()), 0.0);
    do_prepare(blocks);
}

namespace
{

Shift shift_of(Real mu, Real next) noexcept
{
    return {.mu = next, .changed = !identical(mu, next)};
}

Real largest(std::span<const Real> gaps, std::span<const Real> rounding) noexcept
{
    return rounding.empty() ? linalg::infinity_norm(gaps) : linalg::excess_norm(gaps, rounding);
}

Real decreased(Real mu, Real lowest) noexcept
{
    return (std::max)(lowest, (std::min)(Barrier::kLinear * mu, std::pow(mu, Barrier::kPower)));
}

}

Shift Barrier::update(Real mu, const Subproblem &subproblem, Probe &probe, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "barrier");
    check_prepared(blocks_ != nullptr, "barrier", "update");
    return shift_of(mu, do_update(mu, subproblem, probe));
}

Shift Barrier::rested(Real mu, const Subproblem &subproblem)
{
    check_prepared(blocks_ != nullptr, "barrier", "rested");
    return shift_of(mu, do_rested(mu, subproblem));
}

Shift Barrier::accepted(Real mu)
{
    check_prepared(blocks_ != nullptr, "barrier", "accepted");
    return shift_of(mu, do_accepted(mu));
}

Shift Barrier::restored(Real mu)
{
    check_prepared(blocks_ != nullptr, "barrier", "restored");
    return shift_of(mu, do_restored(mu));
}

void Barrier::reset() noexcept
{
    do_reset();
}

Mode Barrier::mode() const noexcept
{
    return Mode::Monotone;
}

bool Barrier::clipped() const noexcept
{
    return false;
}

const Blocks &Barrier::blocks() const noexcept
{
    return *blocks_;
}

void Barrier::do_prepare(const Blocks &) {}

Real Barrier::do_rested(Real mu, const Subproblem &subproblem) noexcept
{
    return decrease(mu, subproblem);
}

Real Barrier::do_accepted(Real mu) noexcept
{
    return mu;
}

Real Barrier::do_restored(Real mu) noexcept
{
    return mu;
}

void Barrier::do_reset() noexcept {}

Real Barrier::error_of(const Subproblem &subproblem, Real mu) noexcept
{
    blocks_->gaps(subproblem.u, subproblem.w, mu, scratch_);
    const Real complementarity = largest(scratch_, subproblem.rounding) / subproblem.scale;
    return linalg::infinity_norm(
        std::array{subproblem.stationarity, subproblem.primal, complementarity});
}

Real Barrier::decrease(Real mu, const Subproblem &subproblem) noexcept
{
    const Real lowest = Tolerances::barrier_floor(subproblem.threshold);
    Real next = decreased(mu, lowest);
    while (next < mu && error_of(subproblem, mu) <= kAccuracy * mu)
    {
        mu = next;
        next = decreased(mu, lowest);
    }
    return mu;
}

Adaptive::Adaptive(const Settings &settings)
    : settings_(settings), window_(to_size(settings.window) + 1, 0.0)
{
}

Real Adaptive::start() const noexcept
{
    return kStart;
}

Mode Adaptive::mode() const noexcept
{
    return mode_;
}

bool Adaptive::clipped() const noexcept
{
    return clipped_;
}

Adaptive::Range Adaptive::range(Real average, const Subproblem &subproblem) const noexcept
{
    const Real floor = Tolerances::barrier_floor(subproblem.threshold) / average;
    return {.lowest = std::clamp(floor, settings_.lowest, settings_.highest),
            .highest = settings_.highest};
}

Real Adaptive::do_update(Real mu, const Subproblem &subproblem, Probe &probe)
{
    clipped_ = false;
    if (mode_ == Mode::Monotone)
    {
        if (!within(subproblem.error, largest()))
        {
            return decrease(mu, subproblem);
        }
        mode_ = Mode::Free;
    }
    else if (failing(subproblem.error))
    {
        return fall_back(subproblem);
    }
    remember(subproblem.error);
    average_ = blocks().average(subproblem.u, subproblem.w);
    if (average_ <= 0.0)
    {
        return floored(0.0, subproblem);
    }
    const Real sigma = centering(average_, subproblem, probe);
    if (!std::isfinite(sigma))
    {
        return fall_back(subproblem);
    }
    clipped_ = sigma < settings_.lowest || sigma > settings_.highest;
    return floored(std::clamp(sigma, settings_.lowest, settings_.highest) * average_, subproblem);
}

Real Adaptive::do_rested(Real mu, const Subproblem &subproblem) noexcept
{
    const Real next = decrease(mu, subproblem);
    if (next < mu)
    {
        mode_ = Mode::Monotone;
    }
    return next;
}

void Adaptive::do_reset() noexcept
{
    next_ = 0;
    filled_ = 0;
    mode_ = Mode::Free;
    clipped_ = false;
    average_ = 0.0;
}

bool Adaptive::failing(Real error) const noexcept
{
    switch (settings_.mode)
    {
    case BarrierMode::Adaptive:
        return filled_ > 0 && !within(error, largest());
    case BarrierMode::Free:
        return false;
    }
    return false;
}

bool Adaptive::within(Real error, Real bound) const noexcept
{
    return error <= settings_.ratio * bound;
}

Real Adaptive::largest() const noexcept
{
    return *std::ranges::max_element(std::span(window_).first(filled_));
}

void Adaptive::remember(Real error) noexcept
{
    window_[next_] = error;
    next_ = (next_ + 1) % window_.size();
    filled_ = (std::min)(filled_ + 1, window_.size());
}

Real Adaptive::floored(Real mu, const Subproblem &subproblem) const noexcept
{
    return (std::max)(mu, Tolerances::barrier_floor(subproblem.threshold));
}

Real Adaptive::fall_back(const Subproblem &subproblem) noexcept
{
    mode_ = Mode::Monotone;
    return decrease(floored(settings_.fallback * average_, subproblem), subproblem);
}

}
