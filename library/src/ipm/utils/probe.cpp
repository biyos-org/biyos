#include "ipm/utils/probe.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/step/step.hpp"
#include "ipm/utils/nonfinite.hpp"
#include "linalg/vector/blend.hpp"

#include <algorithm>
#include <initializer_list>
#include <limits>
#include <utility>

namespace biyos::ipm
{

namespace
{

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

void blend(const Iterate &from, const Iterate &to, Real t, Iterate &out) noexcept
{
    linalg::blend(from.x, to.x, t, out.x);
    linalg::blend(from.s, to.s, t, out.s);
    linalg::blend(from.lambda, to.lambda, t, out.lambda);
    linalg::blend(from.w, to.w, t, out.w);
}

Real unsigned_zero(Real mu) noexcept
{
    return mu + 0.0;
}

void spoil(Iterate &direction) noexcept
{
    std::ranges::fill(direction.x, kNan);
    std::ranges::fill(direction.s, kNan);
    std::ranges::fill(direction.lambda, kNan);
    std::ranges::fill(direction.w, kNan);
}

}

bool NewtonProbe::Sample::holds(Real at) const noexcept
{
    return ready && identical(mu, at);
}

NewtonProbe::NewtonProbe(Methods methods, Origin origin, Counts counts, Index duals, Timing timing)
    : methods_(methods), origin_(origin), timing_(timing),
      first_{.direction = Iterate(counts, duals)}, second_{.direction = Iterate(counts, duals)},
      combined_{.direction = Iterate(counts, duals)}, trial_{.direction = Iterate(counts, duals)}
{
}

void NewtonProbe::clear() noexcept
{
    first_.ready = false;
    second_.ready = false;
    combined_.ready = false;
    trial_.ready = false;
}

bool NewtonProbe::solves(Real requested)
{
    solve(trial_, unsigned_zero(requested));
    return all_finite(trial_.direction);
}

const Iterate &NewtonProbe::direction(Real requested)
{
    const Real mu = unsigned_zero(requested);
    for (const Sample *sample : {&first_, &second_, &combined_})
    {
        if (sample->holds(mu))
        {
            return sample->direction;
        }
    }
    if (!first_.ready)
    {
        take(first_, mu);
        return first_.direction;
    }
    if (!second_.ready)
    {
        take(second_, mu);
        return second_.direction;
    }
    combine(mu);
    return combined_.direction;
}

Lengths NewtonProbe::lengths(const Iterate &direction, Real fraction)
{
    return methods_.step.reach(origin_.iterate, direction, fraction, timing_);
}

void NewtonProbe::take(Sample &sample, Real mu)
{
    if (!trial_.holds(mu))
    {
        solve(sample, mu);
        return;
    }
    std::swap(sample, trial_);
}

void NewtonProbe::solve(Sample &sample, Real mu)
{
    const Newton newton = methods_.kkt.solve(origin_.residuals, mu, sample.direction, timing_);
    if (!newton.refinement)
    {
        spoil(sample.direction);
    }
    sample.mu = mu;
    sample.ready = true;
}

void NewtonProbe::combine(Real mu)
{
    const Real t = (mu - first_.mu) / (second_.mu - first_.mu);
    blend(first_.direction, second_.direction, t, combined_.direction);
    combined_.mu = mu;
    combined_.ready = true;
    if (!all_finite(combined_.direction))
    {
        return;
    }
    const Newton newton = methods_.kkt.refine(origin_.residuals, mu, combined_.direction, timing_);
    if (!newton.refinement)
    {
        spoil(combined_.direction);
    }
}

}
