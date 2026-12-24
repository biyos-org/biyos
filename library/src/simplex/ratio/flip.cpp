#include "simplex/ratio/flip.hpp"

#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace biyos::simplex
{

namespace
{

Real largest(std::span<const Real> direction) noexcept
{
    Real most = 0.0;
    for (const Real rate : direction)
    {
        most = (std::max)(most, std::abs(rate));
    }
    return most;
}

bool outlasts(Real slope, Real drop, std::size_t terms) noexcept
{
    const Noisy spent{.value = drop, .noise = Tolerances::rounding(drop, 0.0, to_offset(terms))};
    return std::isfinite(drop) && Tolerances::exceeds(Noisy{.value = slope}, spent);
}

}

Flip::Flip(const Lookup &lookup)
    : small_(Tolerances(lookup).threshold<Option::PivotThresholdSmall>())
{
}

void Flip::prepare(Index candidates)
{
    movers_.reserve(to_size(candidates));
    flips_.reserve(to_size(candidates));
}

void Flip::reset(Window window)
{
    start_ = window.start;
    growth_ = (1.0 - window.start) / static_cast<Real>(window.steps);
    theta_ = window.start;
    steps_ = window.steps;
    taken_ = 0;
}

Step Flip::choose(std::span<const Real> values,
                  std::span<const Real> direction,
                  const Limits &limits,
                  Real slope)
{
    const Real delta = advance();
    const Real floor = Tolerances::pivot_floor(small_, largest(direction));
    const Real least = gather(values, direction, limits, floor);
    const Real minimum = movers_.empty() ? 0.0 : delta * least;
    flips_.clear();
    Real spent = 0.0;
    while (!movers_.empty())
    {
        const Real bound = nearest();
        const Group group = grouped(bound);
        const Real drop = spent + group.drop;
        if (!outlasts(slope, drop, flips_.size() + group.size))
        {
            const Mover &pivot = movers_[group.pivot];
            const Real forced = (std::min)(bound, delta * pivot.allowance / pivot.magnitude);
            return Step{
                .block = pivot.position,
                .length = (std::max)({pivot.exact, forced, minimum}),
                .minimum = minimum,
                .slope = slope - spent,
                .floor = floor,
                .flips = flips_,
            };
        }
        spent = drop;
        flip(bound);
    }
    return Step{
        .block = std::nullopt,
        .length = kInfinity,
        .minimum = minimum,
        .slope = slope - spent,
        .floor = floor,
        .flips = flips_,
    };
}

Real Flip::advance() noexcept
{
    const Real before = theta_;
    if (taken_ < steps_)
    {
        ++taken_;
        theta_ = (std::min)(1.0, start_ + static_cast<Real>(taken_) * growth_);
        return theta_ - before;
    }
    theta_ = 1.0;
    return 0.0;
}

Real Flip::gather(std::span<const Real> values,
                  std::span<const Real> direction,
                  const Limits &limits,
                  Real floor)
{
    movers_.clear();
    Real least = kInfinity;
    for (std::size_t j = 0; j < values.size(); ++j)
    {
        const Real rate = direction[j];
        const Real magnitude = std::abs(rate);
        if (!(magnitude > floor))
        {
            continue;
        }
        const Real slack = rate > 0.0 ? limits.upper[j] - values[j] : values[j] - limits.lower[j];
        const Real allowance = limits.allowances[j];
        const Real tolerant = (slack + theta_ * allowance) / magnitude;
        if (!std::isfinite(tolerant))
        {
            continue;
        }
        movers_.push_back(Mover{
            .position = to_index(j),
            .exact = slack / magnitude,
            .tolerant = tolerant,
            .magnitude = magnitude,
            .allowance = allowance,
            .width = limits.widths[j],
        });
        least = (std::min)(least, allowance / magnitude);
    }
    return least;
}

Real Flip::nearest() const noexcept
{
    Real bound = kInfinity;
    for (const Mover &mover : movers_)
    {
        bound = (std::min)(bound, mover.tolerant);
    }
    return bound;
}

Flip::Group Flip::grouped(Real bound) const noexcept
{
    Group group{.drop = 0.0, .size = 0, .pivot = movers_.size()};
    for (std::size_t k = 0; k < movers_.size(); ++k)
    {
        const Mover &mover = movers_[k];
        if (mover.exact > bound)
        {
            continue;
        }
        group.drop += mover.magnitude * mover.width;
        ++group.size;
        if (group.pivot == movers_.size() || mover.magnitude > movers_[group.pivot].magnitude)
        {
            group.pivot = k;
        }
    }
    return group;
}

void Flip::flip(Real bound)
{
    std::size_t kept = 0;
    for (const Mover &mover : movers_)
    {
        if (mover.exact > bound)
        {
            movers_[kept++] = mover;
        }
        else
        {
            flips_.push_back(mover.position);
        }
    }
    movers_.resize(kept);
}

}
