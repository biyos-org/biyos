#include "ipm/globalize/filter.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/step/step.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace biyos::ipm
{

namespace
{

constexpr Real kThetaMargin = 1e-5;
constexpr Real kPhiMargin = 1e-5;
constexpr Real kSwitch = 1.0;
constexpr Real kThetaPower = 1.1;
constexpr Real kPhiPower = 2.3;
constexpr Real kArmijo = 1e-4;
constexpr Real kSafety = 0.05;
constexpr Real kCeiling = 1e4;
constexpr Real kFloor = 1e-4;
constexpr Real kBacktrack = 0.5;
constexpr Index kCorrections = 4;
constexpr Real kContraction = 0.25;
constexpr std::size_t kCorners = 4096;

Real phi_of(const Measures &measures, Real mu) noexcept
{
    return measures.objective + mu * measures.barrier;
}

bool switching(Real theta, Real slope, Real alpha) noexcept
{
    return slope < 0.0 &&
           alpha * std::pow(-slope, kPhiPower) > kSwitch * std::pow(theta, kThetaPower);
}

bool armijo(Real phi, Real reference, Real slope, Real alpha) noexcept
{
    return phi <= reference + kArmijo * alpha * slope;
}

bool decreased(const Measures &next, Real phi, const Measures &now, Real reference) noexcept
{
    return next.theta <= (1.0 - kThetaMargin) * now.theta ||
           phi <= reference - kPhiMargin * now.theta;
}

bool contracted(Real theta, Real previous) noexcept
{
    return theta <= kContraction * previous;
}

bool outside(const Measures &next, Real phi, const Measures &corner, Real mu) noexcept
{
    return next.theta < (1.0 - kThetaMargin) * corner.theta ||
           phi < phi_of(corner, mu) - kPhiMargin * corner.theta;
}

bool dominates(const Measures &a, const Measures &b) noexcept
{
    return a.theta <= b.theta &&
           a.objective - kPhiMargin * a.theta <= b.objective - kPhiMargin * b.theta &&
           a.barrier <= b.barrier;
}

}

std::span<const Measures> Filter::corners() const noexcept
{
    return corners_;
}

void Filter::do_prepare(const Setup &setup)
{
    unit_ = setup.unit;
    corrections_ = setup.corrections;
    corners_.clear();
    corners_.reserve((std::min)(to_size(setup.iterations) + 1, kCorners));
    started_ = false;
}

void Filter::do_reset() noexcept
{
    corners_.clear();
}

std::optional<Accepted> Filter::do_accept(Trial &trial, Lengths lengths, Real mu)
{
    const Measures current = trial.current();
    const Slope slope = trial.slope();
    const Reference now{.measures = current,
                        .phi = phi_of(current, mu),
                        .slope = slope.objective + mu * slope.barrier};
    start(current);
    const Real least = Tolerances::step_floor(shortest(now), lengths.primal);
    Real alpha = lengths.primal;
    for (Index trials = 1; alpha > 0.0; ++trials)
    {
        const Measures next = trial.at(alpha);
        const Real phi = phi_of(next, mu);
        if (admitted(next, phi, mu) && sufficient(now, next, phi, alpha))
        {
            return Accepted{.lengths = {.primal = alpha, .dual = lengths.dual},
                            .trials = trials,
                            .kind = take(now, phi, alpha)};
        }
        if (corrections_ && trials == 1 && std::isfinite(next.objective) &&
            next.theta >= now.measures.theta)
        {
            const Series series = second_order(trial, now, alpha, mu);
            trials += series.count;
            if (series.taken)
            {
                return adopt(now, *series.taken, trials, mu);
            }
        }
        alpha *= kBacktrack;
        if (alpha < least)
        {
            break;
        }
    }
    return std::nullopt;
}

bool Filter::do_acceptable(const Measures &measures, Real mu) const noexcept
{
    return admitted(measures, phi_of(measures, mu), mu);
}

void Filter::do_augment(const Measures &measures)
{
    start(measures);
    insert(measures);
}

void Filter::start(const Measures &first) noexcept
{
    if (started_)
    {
        return;
    }
    theta_max_ = kCeiling * (std::max)(unit_, first.theta);
    theta_min_ = kFloor * (std::max)(unit_, first.theta);
    started_ = true;
}

Real Filter::shortest(const Reference &now) const noexcept
{
    const Real theta = now.measures.theta;
    if (now.slope >= 0.0)
    {
        return kSafety * kThetaMargin;
    }
    const Real margin = (std::min)(kThetaMargin, kPhiMargin * theta / -now.slope);
    if (theta > theta_min_)
    {
        return kSafety * margin;
    }
    const Real switched = kSwitch * std::pow(theta, kThetaPower) / std::pow(-now.slope, kPhiPower);
    return kSafety * (std::min)(margin, switched);
}

bool Filter::sufficient(const Reference &now,
                        const Measures &next,
                        Real phi,
                        Real alpha) const noexcept
{
    if (now.measures.theta <= theta_min_ && switching(now.measures.theta, now.slope, alpha))
    {
        return armijo(phi, now.phi, now.slope, alpha);
    }
    return decreased(next, phi, now.measures, now.phi);
}

Filter::Series Filter::second_order(Trial &trial, const Reference &now, Real alpha, Real mu) const
{
    Real weight = alpha;
    Real theta = now.measures.theta;
    for (Index count = 1; count <= kCorrections; ++count)
    {
        const Corrected point = trial.correct(weight, mu);
        const Real phi = phi_of(point.measures, mu);
        if (!admitted(point.measures, phi, mu))
        {
            return {.taken = std::nullopt, .count = count};
        }
        if (sufficient(now, point.measures, phi, alpha))
        {
            return {.taken = point, .count = count};
        }
        if (!contracted(point.measures.theta, theta))
        {
            return {.taken = std::nullopt, .count = count};
        }
        theta = point.measures.theta;
        weight = point.lengths.primal;
    }
    return {.taken = std::nullopt, .count = kCorrections};
}

Accepted Filter::adopt(const Reference &now, const Corrected &point, Index trials, Real mu)
{
    return Accepted{.lengths = point.lengths,
                    .trials = trials,
                    .kind = take(now, phi_of(point.measures, mu), point.lengths.primal),
                    .along_correction = true};
}

Acceptance Filter::take(const Reference &now, Real phi, Real alpha)
{
    const Acceptance kind = kind_of(now, phi, alpha);
    if (kind == Acceptance::Feasibility)
    {
        insert(now.measures);
    }
    return kind;
}

Acceptance Filter::kind_of(const Reference &now, Real phi, Real alpha) noexcept
{
    if (switching(now.measures.theta, now.slope, alpha) && armijo(phi, now.phi, now.slope, alpha))
    {
        return Acceptance::Objective;
    }
    return Acceptance::Feasibility;
}

bool Filter::admitted(const Measures &next, Real phi, Real mu) const noexcept
{
    const auto clear = [&](const Measures &corner) { return outside(next, phi, corner, mu); };
    return std::isfinite(phi) && next.theta < theta_max_ && std::ranges::all_of(corners_, clear);
}

void Filter::insert(const Measures &corner)
{
    std::erase_if(corners_, [&](const Measures &held) { return dominates(corner, held); });
    corners_.push_back(corner);
}

}
