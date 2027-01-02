#include "ipm/utils/trial.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/step/step.hpp"
#include "ipm/utils/nonfinite.hpp"
#include "linalg/vector/axpy.hpp"
#include "linalg/vector/dot.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <numeric>
#include <span>
#include <vector>

namespace biyos::ipm
{

using biyos::all_finite;

namespace
{

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Measures kBroken{.theta = kNan, .objective = kNan, .barrier = kNan};
constexpr Measures kOverflow{.theta = kInfinity, .objective = kInfinity, .barrier = kInfinity};

void accumulate(Real weight, std::span<const Real> added, std::span<Real> sum) noexcept
{
    for (std::size_t i = 0; i < sum.size(); ++i)
    {
        sum[i] = weight * sum[i] + added[i];
    }
}

Real magnitude_of(const Values &values, std::span<const Real> x) noexcept
{
    Real sum = std::abs(values.objective);
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        sum += std::abs(values.gradient[j] * x[j]);
    }
    return sum;
}

}

Line::Line(Form &form,
           const Blocks &blocks,
           const Violation &violation,
           const Tolerances &tolerances,
           Point point,
           Methods methods,
           Timing timing)
    : form_(form), blocks_(blocks), violation_(violation), tolerances_(tolerances), point_(point),
      methods_(methods), timing_(timing),
      values_{.objective = 0.0,
              .gradient = {},
              .rows = std::vector<Real>(to_size(form.counts().rows)),
              .jacobian = {},
              .restoration = std::nullopt},
      x_(to_size(form.counts().variables)), s_(to_size(form.counts().slacks)),
      u_(to_size(blocks.size())), du_(u_.size()), primal_(values_.rows.size()),
      chain_(primal_.size()), magnitudes_(primal_.size()), right_(form.counts(), blocks.size()),
      correction_(form.counts(), blocks.size())
{
}

Measures Line::current(Real mu)
{
    const Iterate &iterate = point_.iterate;
    Measures measures =
        measures_of(iterate.x, iterate.s, point_.values.objective, point_.residuals.primal);
    estimate(mu);
    measures.noise = noise_;
    return measures;
}

Slope Line::slope()
{
    return slope(point_.direction);
}

Slope Line::slope(const Iterate &direction)
{
    const Iterate &iterate = point_.iterate;
    const std::vector<Real> &gradient = point_.values.gradient;
    blocks_.select(iterate.x, iterate.s, u_);
    blocks_.apply(direction.x, direction.s, du_);
    const Real theta =
        violation_.slope(form_, point_.values, direction, point_.residuals.primal, primal_);
    return {.theta = theta,
            .objective =
                std::inner_product(gradient.begin(), gradient.end(), direction.x.begin(), 0.0),
            .barrier = blocks_.slope(u_, du_)};
}

Real Line::price()
{
    return violation_.price(point_.iterate.lambda);
}

Real Line::unmoved()
{
    const Iterate &iterate = point_.iterate;
    const Iterate &direction = point_.direction;
    return (std::min)(Tolerances::unmoved(iterate.x, direction.x),
                      Tolerances::unmoved(iterate.s, direction.s));
}

Measures Line::at(Real alpha)
{
    std::ranges::copy(point_.residuals.primal, chain_.begin());
    return along(point_.direction, alpha);
}

Corrected Line::correct(Real weight, Real mu)
{
    accumulate(weight, primal_, chain_);
    right_ = point_.residuals;
    std::ranges::copy(chain_, right_.primal.begin());
    const Newton newton = methods_.kkt.solve(right_, mu, correction_, timing_);
    if (!newton.refinement || !all_finite(correction_))
    {
        return {.measures = kBroken, .lengths = {}};
    }
    const Lengths lengths = methods_.step.lengths(point_.iterate, correction_, mu, timing_);
    const Real slope =
        violation_.slope(form_, point_.values, correction_, point_.residuals.primal, primal_);
    return {.measures = along(correction_, lengths.primal), .lengths = lengths, .slope = slope};
}

Corrected Line::arc(const Iterate &direction, Real length, Real mu)
{
    const Measures straight = along(direction, length);
    if (!std::isfinite(straight.objective))
    {
        return {.measures = kBroken, .lengths = {}};
    }
    straighten();
    linalg::axpy(length, direction.x, correction_.x);
    linalg::axpy(length, direction.s, correction_.s);
    if (!all_finite(correction_))
    {
        return {.measures = kBroken, .lengths = {}};
    }
    const Lengths lengths = methods_.step.lengths(point_.iterate, correction_, mu, timing_);
    return {.measures = along(correction_, lengths.primal), .lengths = lengths};
}

void Line::straighten()
{
    std::ranges::fill(correction_.x, 0.0);
    std::ranges::fill(correction_.s, 0.0);
    std::ranges::fill(correction_.w, 0.0);
    std::ranges::transform(primal_,
                           point_.residuals.primal,
                           correction_.lambda.begin(),
                           std::minus<>());
    if (!primal_.empty())
    {
        methods_.kkt.invert(correction_, timing_);
    }
    std::ranges::fill(correction_.lambda, 0.0);
}

const Iterate &Line::correction() const noexcept
{
    return correction_;
}

void Line::estimate(Real mu)
{
    const Timer timer(timing_.stream, timing_.tree, "ipm", "noise");
    const Iterate &iterate = point_.iterate;
    const Values &values = point_.values;
    const Real objective = tolerances_.noise(magnitude_of(values, iterate.x));
    const Real barrier = Tolerances::roundoff(mu * blocks_.magnitude(u_));
    noise_ = {.theta = violation_.noise(form_, values, iterate, magnitudes_),
              .phi = objective + barrier};
}

Measures Line::along(const Iterate &direction, Real alpha)
{
    advance(point_.iterate.x, direction.x, alpha, x_);
    advance(point_.iterate.s, direction.s, alpha, s_);
    return measure(x_, s_);
}

Measures Line::measure(std::span<const Real> x, std::span<const Real> s)
{
    form_.values_at(x, values_, timing_);
    primal(form_, values_.rows, s, primal_);
    if (!std::isfinite(values_.objective) || !all_finite(values_.rows))
    {
        ++nonfinite_;
        return kOverflow;
    }
    return measures_of(x, s, values_.objective, primal_);
}

Measures Line::lagrangian()
{
    const Iterate &iterate = point_.iterate;
    Measures measures = measure(iterate.x, iterate.s);
    measures.objective -= linalg::dot(iterate.lambda, primal_);
    measures.noise.phi += price() * measures.noise.theta;
    return measures;
}

Index Line::nonfinite() const noexcept
{
    return nonfinite_;
}

Measures Line::measures_of(std::span<const Real> x,
                           std::span<const Real> s,
                           Real objective,
                           std::span<const Real> residual)
{
    blocks_.select(x, s, u_);
    return {.theta = violation_.norm(residual),
            .objective = objective,
            .barrier = blocks_.barrier(u_),
            .noise = noise_};
}

}
