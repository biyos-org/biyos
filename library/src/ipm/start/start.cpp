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
#include <cstdint>
#include <random>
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

struct Span
{
    Real low;
    Real high;
};

Span inner(Real lower, Real upper) noexcept
{
    const Real width = upper - lower;
    return {.low = std::isfinite(lower) ? lower + margin(lower, width) : lower,
            .high = std::isfinite(upper) ? upper - margin(upper, width) : upper};
}

Real pushed(Real value, Real lower, Real upper) noexcept
{
    const Span span = inner(lower, upper);
    return (std::max)(span.low, (std::min)(value, span.high));
}

Real drawn(std::mt19937_64 &draws) noexcept
{
    constexpr int kSpare = 11;
    return static_cast<Real>(draws() >> kSpare) * 0x1p-53;
}

Real moved(Real value, Real lower, Real upper, Real share) noexcept
{
    const Span span = inner(lower, upper);
    const Real reach = Start::kMagnitude * (std::max)(1.0, std::abs(value));
    const Real low = (std::max)(span.low, value - reach);
    const Real high = (std::min)(span.high, value + reach);
    return low + share * (high - low);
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

void Start::scatter(const Form &form, int seed, Iterate &iterate, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "start");
    std::mt19937_64 draws(static_cast<std::uint64_t>(seed));
    const Box &box = form.relaxed().x;
    for (std::size_t j = 0; j < iterate.x.size(); ++j)
    {
        iterate.x[j] = moved(iterate.x[j], box.lower[j], box.upper[j], drawn(draws));
    }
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
