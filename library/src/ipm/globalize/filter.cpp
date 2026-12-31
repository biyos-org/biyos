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
constexpr Real kSafety = 0.05;
constexpr Real kCeiling = 1e4;
constexpr Real kFloor = 1e-4;
constexpr Index kCorrections = 4;
constexpr Real kContraction = 0.25;
constexpr std::size_t kCorners = 4096;

Noisy theta_of(const Measures &measures) noexcept
{
    return {.value = measures.theta, .noise = measures.noise.theta};
}

Noisy phi_of(const Measures &measures, Real mu) noexcept
{
    return {.value = measures.objective + mu * measures.barrier, .noise = measures.noise.phi};
}

Noisy objective_of(const Measures &measures) noexcept
{
    return {.value = measures.objective, .noise = measures.noise.phi};
}

Noisy shifted(Noisy reference, Real by) noexcept
{
    return {.value = reference.value + by, .noise = reference.noise};
}

Noisy predicted(Noisy from, Real change) noexcept
{
    return {.value = from.value + change, .noise = 0.0};
}

bool same(Noisy a, Noisy b) noexcept
{
    return !Tolerances::exceeds(a, b) && !Tolerances::exceeds(b, a);
}

bool lowered(Noisy value, Noisy target, Noisy other, Noisy before) noexcept
{
    return Tolerances::exceeds(target, value) ||
           (!Tolerances::exceeds(value, target) && !Tolerances::exceeds(other, before));
}

Real phi_margin(Real theta, Real scale) noexcept
{
    return kPhiMargin * scale * theta;
}

bool switching(Real theta, Real slope, Real alpha) noexcept
{
    return slope < 0.0 &&
           alpha * std::pow(-slope, kPhiPower) > kSwitch * std::pow(theta, kThetaPower);
}

bool armijo(Noisy phi, Noisy reference, Real slope, Real alpha) noexcept
{
    return !Tolerances::exceeds(phi, shifted(reference, kArmijo * alpha * slope));
}

Noisy target_of(const Measures &now) noexcept
{
    return {.value = (1.0 - kThetaMargin) * now.theta, .noise = now.noise.theta};
}

bool decreased(const Measures &next,
               Noisy phi,
               const Measures &now,
               Noisy reference,
               Real scale) noexcept
{
    const Noisy theta = theta_of(next);
    const Noisy before = theta_of(now);
    const Noisy level = shifted(reference, -phi_margin(now.theta, scale));
    return lowered(theta, target_of(now), phi, reference) || lowered(phi, level, theta, before);
}

bool improved(const Measures &next,
              Noisy phi,
              const Measures &now,
              Noisy reference,
              Real scale) noexcept
{
    return !Tolerances::exceeds(theta_of(next), target_of(now)) ||
           decreased(next, phi, now, reference, scale);
}

bool paid(Noisy phi, Noisy reference, Real charge) noexcept
{
    return Tolerances::exceeds(shifted(reference, -charge), phi);
}

bool unchanged(const Measures &next, Noisy phi, const Measures &now, Noisy reference) noexcept
{
    return same(theta_of(next), theta_of(now)) && same(phi, reference);
}

bool raised(const Measures &next, const Measures &now) noexcept
{
    return Tolerances::exceeds(theta_of(next), theta_of(now));
}

bool contracted(Real theta, Real previous) noexcept
{
    return theta <= kContraction * previous;
}

bool outside(const Measures &next, Noisy phi, const Measures &corner, Real mu, Real scale) noexcept
{
    return decreased(next, phi, corner, phi_of(corner, mu), scale);
}

Real climb(Noisy theta, Real slope, Real length) noexcept
{
    const Real change = length * slope;
    return Tolerances::exceeds(predicted(theta, change), theta) ? change : 0.0;
}

Accepted accepted_at(Real alpha,
                     Lengths lengths,
                     Index trials,
                     Acceptance kind,
                     bool silent) noexcept
{
    return Accepted{.lengths = {.primal = alpha, .dual = lengths.dual},
                    .trials = trials,
                    .kind = kind,
                    .silent = silent};
}

bool dominates(const Measures &a, const Measures &b, Real scale) noexcept
{
    const Real first = a.objective - phi_margin(a.theta, scale);
    const Real second = b.objective - phi_margin(b.theta, scale);
    return a.theta <= b.theta && first <= second && a.barrier <= b.barrier;
}

}

std::span<const Measures> Filter::corners() const noexcept
{
    return corners_;
}

void Filter::do_prepare(const Setup &setup)
{
    unit_ = setup.unit;
    scale_ = setup.scale;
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
    const Measures current = trial.current(mu);
    const Slope slope = trial.slope();
    const Reference now{.measures = current,
                        .phi = phi_of(current, mu),
                        .slope = slope.objective + mu * slope.barrier,
                        .length = lengths.primal,
                        .price = (std::max)(kPhiMargin * scale_, trial.price()),
                        .rise = climb(theta_of(current), slope.theta, lengths.primal)};
    start(current);
    const Real rounding = trial.unmoved();
    const Real least = (std::max)(Tolerances::step_floor(shortest(now), lengths.primal), rounding);
    Real alpha = lengths.primal;
    for (Index trials = 1; alpha > 0.0; ++trials)
    {
        const Measures next = trial.at(alpha);
        const Noisy phi = phi_of(next, mu);
        const bool full = trials == 1;
        const Pricing pricing = full ? Pricing::Full : Pricing::Cut;
        if (const std::optional<Acceptance> kind = judge(now, next, phi, alpha, mu, pricing))
        {
            return accepted_at(alpha, lengths, trials, *kind, silent(now, next, phi));
        }
        if (corrections_ && full && std::isfinite(next.objective) &&
            next.theta >= now.measures.theta)
        {
            const Series series = second_order(trial, now, alpha, mu);
            trials += series.count;
            if (series.taken)
            {
                return adopt(now, *series.taken, trials, mu);
            }
        }
        if (full && next.theta <= theta_min_)
        {
            if (const std::optional<Acceptance> kind =
                    judge(now, next, phi, alpha, mu, Pricing::Off))
            {
                return accepted_at(alpha, lengths, trials, *kind, silent(now, next, phi));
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
    if (now.slope >= 0.0 || theta > theta_min_)
    {
        return kSafety * kThetaMargin;
    }
    const Real margin = (std::min)(kThetaMargin, phi_margin(theta, scale_) / -now.slope);
    const Real switched = kSwitch * std::pow(theta, kThetaPower) / std::pow(-now.slope, kPhiPower);
    return kSafety * (std::min)(margin, switched);
}

bool Filter::flat(const Reference &now) noexcept
{
    const Noisy theta = theta_of(now.measures);
    return !(now.rise > 0.0) && same(predicted(theta, -now.length * theta.value), theta) &&
           same(predicted(now.phi, now.length * now.slope), now.phi);
}

std::optional<Acceptance> Filter::judge(const Reference &now,
                                        const Measures &next,
                                        Noisy phi,
                                        Real alpha,
                                        Real mu,
                                        Pricing pricing)
{
    if (!admitted(next, phi, mu))
    {
        return std::nullopt;
    }
    if (sufficient(now, next, phi, alpha, pricing))
    {
        return take(now, next, phi, alpha);
    }
    if (flat(now) && unchanged(next, phi, now.measures, now.phi))
    {
        return Acceptance::Equal;
    }
    return std::nullopt;
}

bool Filter::sufficient(const Reference &now,
                        const Measures &next,
                        Noisy phi,
                        Real alpha,
                        Pricing pricing) const noexcept
{
    const Real theta = now.measures.theta;
    if (theta <= theta_min_ && switching(theta, now.slope, alpha))
    {
        return armijo(phi, now.phi, now.slope, alpha);
    }
    if (charged(now, next, alpha, pricing))
    {
        const Real charge = phi_margin(theta, scale_) + now.price * rise_of(now, next, alpha);
        return paid(phi, now.phi, charge);
    }
    return covered(now, next, alpha, pricing) && improved(next, phi, now.measures, now.phi, scale_);
}

bool Filter::covered(const Reference &now,
                     const Measures &next,
                     Real alpha,
                     Pricing pricing) const noexcept
{
    const Real rise = rise_of(now, next, alpha);
    if (now.measures.theta <= theta_min_ || !(rise > 0.0))
    {
        return true;
    }
    const Real charge = priced(now, next, alpha, pricing) ? now.price * rise : 0.0;
    return paid(objective_of(next), objective_of(now.measures), charge);
}

Real Filter::rise_of(const Reference &now, const Measures &next, Real alpha) noexcept
{
    if (raised(next, now.measures))
    {
        return next.theta - now.measures.theta;
    }
    return raised(now.measures, next) ? 0.0 : part_of(now, alpha);
}

Real Filter::part_of(const Reference &now, Real alpha) noexcept
{
    return alpha / now.length * now.rise;
}

bool Filter::charged(const Reference &now,
                     const Measures &next,
                     Real alpha,
                     Pricing pricing) const noexcept
{
    const Real theta = now.measures.theta;
    return theta <= theta_min_ && !switching(theta, now.slope, alpha) &&
           rise_of(now, next, alpha) > 0.0 && priced(now, next, alpha, pricing);
}

bool Filter::priced(const Reference &now,
                    const Measures &next,
                    Real alpha,
                    Pricing pricing) noexcept
{
    switch (pricing)
    {
    case Pricing::Full:
        return true;
    case Pricing::Cut:
        return next.theta - now.measures.theta <= alpha * now.measures.theta + part_of(now, alpha);
    case Pricing::Off:
        return false;
    }
    return true;
}

Filter::Series Filter::second_order(Trial &trial, const Reference &now, Real alpha, Real mu) const
{
    Real weight = alpha;
    Real theta = now.measures.theta;
    Reference turned = now;
    for (Index count = 1; count <= kCorrections; ++count)
    {
        const Corrected point = trial.correct(weight, mu);
        turned.rise = climb(theta_of(now.measures), point.slope, point.lengths.primal);
        const Noisy phi = phi_of(point.measures, mu);
        if (!admitted(point.measures, phi, mu))
        {
            return {.taken = std::nullopt, .count = count};
        }
        if (sufficient(turned, point.measures, phi, alpha, Pricing::Full))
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
    const Noisy phi = phi_of(point.measures, mu);
    return Accepted{.lengths = point.lengths,
                    .trials = trials,
                    .kind = take(now, point.measures, phi, point.lengths.primal),
                    .along_correction = true,
                    .silent = silent(now, point.measures, phi)};
}

Acceptance Filter::take(const Reference &now, const Measures &next, Noisy phi, Real alpha)
{
    const Acceptance kind = kind_of(now, phi, alpha);
    if (kind == Acceptance::Feasibility)
    {
        insert(decreased(next, phi, now.measures, now.phi, scale_) ? now.measures : next);
    }
    return kind;
}

Acceptance Filter::kind_of(const Reference &now, Noisy phi, Real alpha) const noexcept
{
    if (switching(now.measures.theta, now.slope, alpha) && armijo(phi, now.phi, now.slope, alpha))
    {
        return Acceptance::Objective;
    }
    return Acceptance::Feasibility;
}

bool Filter::silent(const Reference &now, const Measures &next, Noisy phi) const noexcept
{
    return !Tolerances::exceeds(target_of(now.measures), theta_of(next)) &&
           !paid(phi, now.phi, phi_margin(now.measures.theta, scale_));
}

bool Filter::admitted(const Measures &next, Noisy phi, Real mu) const noexcept
{
    const auto clear = [&](const Measures &corner)
    { return outside(next, phi, corner, mu, scale_); };
    return std::isfinite(phi.value) && next.theta < theta_max_ &&
           std::ranges::all_of(corners_, clear);
}

void Filter::insert(const Measures &corner)
{
    std::erase_if(corners_, [&](const Measures &held) { return dominates(corner, held, scale_); });
    corners_.push_back(corner);
}

}
