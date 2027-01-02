#include "ipm/saddle/saddle.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/saddle/curvature.hpp"
#include "ipm/step/step.hpp"
#include "ipm/utils/progress.hpp"
#include "ipm/utils/trial.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>

namespace biyos::ipm
{

namespace
{

Noisy lowered(Noisy from, Real by) noexcept
{
    return {.value = from.value - by, .noise = from.noise};
}

Noisy raised(Noisy from, Real by) noexcept
{
    return {.value = from.value + by, .noise = from.noise};
}

}

Real Corner::charge(Real later) const noexcept
{
    return price * (std::max)(0.0, later - theta);
}

Saddle::Saddle(Curvature curvature, Line &line, Step &step, const Iterate &iterate, Timing timing)
    : curvature_(std::move(curvature)), line_(line), step_(step), iterate_(iterate),
      timing_(timing), direction_(iterate)
{
}

void Saddle::clear() noexcept
{
    corner_ = {};
}

bool Saddle::below(Real objective, Real margin) const noexcept
{
    const Noisy level = lowered(corner_.objective, margin);
    return std::isfinite(objective) &&
           Tolerances::exceeds(level, {.value = objective, .noise = 0.0});
}

Real Saddle::charge(Real theta) const noexcept
{
    return corner_.charge(theta);
}

bool Saddle::beaten(Real margin) const noexcept
{
    return below(reached_, margin);
}

std::optional<Accepted> Saddle::descent(std::span<const Real> hessian, const Loose &loose, Real mu)
{
    const Timer timer(timing_.stream, timing_.tree, "ipm", "saddle");
    const std::optional<Real> quotient = curvature_.negative(hessian, loose);
    if (!quotient)
    {
        debug(timing_.stream, "no negative curvature is found at the point");
        return std::nullopt;
    }
    const Real unit = aim(mu);
    const Measures now = line_.current(mu);
    const Corner corner{.objective = {.value = now.objective, .noise = now.noise.phi},
                        .theta = now.theta,
                        .price = line_.price()};
    const Real gain = -0.5 * *quotient * unit * unit;
    const std::optional<Accepted> accepted = search(now, corner, gain, mu);
    if (!accepted)
    {
        debug(timing_.stream,
              "the point curves downwards and no step along it lowers the objective");
        return std::nullopt;
    }
    inform(timing_.stream, "the point is a saddle and the solve leaves it");
    corner_ = corner;
    return accepted;
}

Real Saddle::aim(Real mu)
{
    const Iterate &found = curvature_.direction();
    const Real reach = curvature_.reach();
    if (!std::isnormal(reach))
    {
        return 0.0;
    }
    const Slope slope = line_.slope(found);
    const Real unit = (slope.objective + mu * slope.barrier > 0.0 ? -1.0 : 1.0) / reach;
    std::ranges::fill(direction_.x, 0.0);
    std::ranges::fill(direction_.s, 0.0);
    std::ranges::fill(direction_.w, 0.0);
    move(direction_, found, {.primal = unit, .rows = 0.0, .bounds = 0.0});
    return unit;
}

std::optional<Accepted> Saddle::search(const Measures &now, const Corner &from, Real gain, Real mu)
{
    const Noisy phi = phi_of(now, mu);
    Real length = step_.lengths(iterate_, direction_, mu, timing_).primal;
    for (Index trials = 1;; ++trials)
    {
        const Real fall = gain * length * length;
        if (!Tolerances::exceeds(phi, lowered(phi, fall)))
        {
            return std::nullopt;
        }
        const Corrected point = line_.arc(direction_, length, mu);
        const Real charge = from.charge(point.measures.theta);
        const Noisy merit = raised(phi_of(point.measures, mu), charge);
        const Real objective = point.measures.objective + charge;
        reached_ = (std::max)(objective, from.objective.value - fall);
        const Real least = kArmijo * fall;
        if (std::isfinite(merit.value) && Tolerances::exceeds(lowered(phi, least), merit) &&
            Tolerances::exceeds(lowered(from.objective, least),
                                {.value = objective, .noise = now.noise.phi}))
        {
            return Accepted{.lengths = point.lengths, .trials = trials};
        }
        length *= kBacktrack;
    }
}

}
