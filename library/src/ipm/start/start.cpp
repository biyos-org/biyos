#include "ipm/start/start.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/layout.hpp"
#include "ipm/kkt/kkt.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::ipm
{

namespace
{

Real margin(Real bound, Real width) noexcept
{
    return (std::min)(Start::kMagnitude * (std::max)(1.0, std::abs(bound)), Start::kWidth * width);
}

Real pushed(Real value, Real lower, Real upper) noexcept
{
    const Real width = upper - lower;
    const Real low = std::isfinite(lower) ? lower + margin(lower, width) : lower;
    const Real high = std::isfinite(upper) ? upper - margin(upper, width) : upper;
    return (std::max)(low, (std::min)(value, high));
}

Real raised(Real least) noexcept
{
    return (std::max)(1.0, least);
}

void push_into(const Box &box, std::span<Real> values) noexcept
{
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        values[i] = pushed(values[i], box.lower[i], box.upper[i]);
    }
}

}

void Start::prepare(const Form &form, const Blocks &blocks, Kkt &kkt, const Correction &correction)
{
    do_prepare(form, blocks, kkt, correction);
}

void Start::point(const Form &form, std::span<const Real> start, Iterate &iterate, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "start");
    reduce(form.layout().variables, start, iterate.x);
    do_point(form, iterate.x);
}

std::vector<Index> Start::complete(const Form &form,
                                   const Blocks &blocks,
                                   const Values &values,
                                   Real mu,
                                   Iterate &iterate,
                                   Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "start");
    reduce(form.layout().rows, values.rows, iterate.s);
    push_into(form.relaxed().s, iterate.s);
    std::ranges::copy(form.original().multipliers.rows, iterate.lambda.begin());
    const std::vector<Real> least = blocks.least(form, mu);
    std::ranges::transform(least, iterate.w.begin(), raised);
    do_complete(form, values, iterate, timing);
    std::vector<Real> bounds(iterate.x.size());
    reduce(form.layout().variables, form.original().multipliers.variables, bounds);
    return blocks.take(bounds, least, iterate.w);
}

void Start::do_prepare(const Form &, const Blocks &, Kkt &, const Correction &) {}

void Start::do_complete(const Form &, const Values &, Iterate &, Timing) {}

void Start::push(const Form &form, std::span<Real> x) noexcept
{
    push_into(form.relaxed().x, x);
}

}
