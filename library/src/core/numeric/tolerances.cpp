#include "core/numeric/tolerances.hpp"

#include "core/numbers.hpp"
#include "core/numeric/exact.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/thresholds.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos
{

namespace
{

constexpr Real kFloor = 0.1;
constexpr Real kMove = 10.0;
constexpr Offset kRoundings = 5;
constexpr Real kRatioRoundings = 3.0;
constexpr Real kHalfDigits = 0x1p-26;
static_assert(kHalfDigits * kHalfDigits == kEpsilon);

bool same_infinity(Real a, Real b)
{
    return std::isinf(a) && std::isinf(b) && std::signbit(a) == std::signbit(b);
}

bool close(Real a, Real b, Real absolute, Real relative)
{
    if (std::isinf(a) || std::isinf(b))
    {
        return same_infinity(a, b);
    }
    const Real scale = (std::max)({1.0, std::abs(a), std::abs(b)});
    return std::abs(a - b) <= absolute || std::abs(a / scale - b / scale) <= relative;
}

Real below(Real value) noexcept
{
    return std::nextafter(value, -kInfinity);
}

Real above(Real value) noexcept
{
    return std::nextafter(value, kInfinity);
}

Real raised(Real rounded, Real error) noexcept
{
    return error > 0.0 ? above(rounded) : rounded;
}

Real highest(Real upper, Band band) noexcept
{
    if (!bounded(upper))
    {
        return upper;
    }
    const Real scale = Tolerances::scale_of(upper);
    const Real absolute = above(band.absolute);
    const Real relative = above(upper / scale + above(band.relative));
    const Real shifted = raised(upper + absolute, sum_error(upper, absolute));
    const Real scaled = raised(scale * relative, product_error(scale, relative));
    return (std::max)(shifted, scaled);
}

Real safe_edge(Real upper, Band band) noexcept
{
    if (!bounded(upper))
    {
        return upper;
    }
    const Real scaled = below(band.relative * Tolerances::scale_of(upper));
    const Real reach = (std::max)(band.absolute, scaled);
    return (std::max)(upper, below(upper + reach));
}

std::array<Real, kThresholds.size()> thresholds_of(const Lookup &lookup)
{
    std::array<Real, kThresholds.size()> values{};
    for (std::size_t i = 0; i < kThresholds.size(); ++i)
    {
        values[i] = lookup.get_double(kThresholds[i]);
    }
    return values;
}

}

Tolerances::Tolerances(const Lookup &lookup)
    : feasabs_(lookup.get_double(Option::FeasAbs)), feasrel_(lookup.get_double(Option::FeasRel)),
      cmpabs_(lookup.get_double(Option::CmpAbs)), cmprel_(lookup.get_double(Option::CmpRel)),
      inttol_(lookup.get_double(Option::IntTol)), zerotol_(lookup.get_double(Option::ZeroTol)),
      stationarity_{lookup.get_double(Option::StatAbs), lookup.get_double(Option::StatRel)},
      complementarity_{lookup.get_double(Option::ComplAbs), lookup.get_double(Option::ComplRel)},
      gap_{lookup.get_double(Option::GapAbs), lookup.get_double(Option::GapRel)},
      thresholds_(thresholds_of(lookup))
{
}

bool Tolerances::is_zero(Real x) const noexcept
{
    return std::abs(x) <= zerotol_;
}

bool Tolerances::approx_equal(Real a, Real b) const noexcept
{
    return close(a, b, feasabs_, feasrel_);
}

bool Tolerances::at_most(Real a, Real b) const noexcept
{
    return a <= b || approx_equal(a, b);
}

bool Tolerances::compares_equal(Real a, Real b) const noexcept
{
    return close(a, b, cmpabs_, cmprel_);
}

bool Tolerances::compares_at_most(Real a, Real b) const noexcept
{
    return a <= b || compares_equal(a, b);
}

bool Tolerances::satisfies_lower(Real x, Real lower) const noexcept
{
    return satisfies_lower(x, lower, Band{});
}

bool Tolerances::satisfies_upper(Real x, Real upper) const noexcept
{
    return satisfies_upper(x, upper, Band{});
}

bool Tolerances::satisfies_lower(Real x, Real lower, Band own) const noexcept
{
    if (!bounded(lower) || !bounded(x))
    {
        return x >= lower;
    }
    const Real scale = scale_of(lower);
    return within(lower - x, lower / scale - x / scale, feasibility(own));
}

bool Tolerances::satisfies_upper(Real x, Real upper, Band own) const noexcept
{
    if (!bounded(upper) || !bounded(x))
    {
        return x <= upper;
    }
    const Real scale = scale_of(upper);
    return within(x - upper, x / scale - upper / scale, feasibility(own));
}

bool Tolerances::satisfies(Real x, Real lower, Real upper, Band own) const noexcept
{
    if (!limited(lower, upper))
    {
        return true;
    }
    return std::isfinite(x) && satisfies_lower(x, lower, own) && satisfies_upper(x, upper, own);
}

Band Tolerances::feasibility(Band own) const noexcept
{
    return {.absolute = std::isnan(own.absolute) ? feasabs_ : own.absolute,
            .relative = std::isnan(own.relative) ? feasrel_ : own.relative};
}

Real Tolerances::allowance(Real bound, Band own) const noexcept
{
    return allowance_of(bound, feasibility(own));
}

Real Tolerances::allowance_of(Real bound, Band band) noexcept
{
    return (std::max)(band.absolute, band.relative * scale_of(bound));
}

Tolerances::Range Tolerances::accepted(Real lower, Real upper, Band own) const noexcept
{
    const Band band = feasibility(own);
    return {.lower = -highest(-lower, band), .upper = highest(upper, band)};
}

Tolerances::Range Tolerances::assured(Real lower, Real upper, Band own) const noexcept
{
    const Band band = feasibility(own);
    return {.lower = -safe_edge(-lower, band), .upper = safe_edge(upper, band)};
}

Real Tolerances::weight(Real bound, Band own) const noexcept
{
    return (std::max)(kEpsilon, allowance(bound, own));
}

Real Tolerances::violation_unit(std::span<const Real> weights) noexcept
{
    if (weights.empty())
    {
        return 1.0;
    }
    Real sum = 0.0;
    for (const Real weight : weights)
    {
        sum += 1.0 / weight;
    }
    return sum;
}

Real Tolerances::violation_scale(std::span<const Real> weights) noexcept
{
    if (weights.empty())
    {
        return 1.0;
    }
    return static_cast<Real>(weights.size()) / violation_unit(weights);
}

Real Tolerances::scale_of(Real bound) noexcept
{
    return bounded(bound) ? (std::max)(1.0, std::abs(bound)) : 1.0;
}

Real Tolerances::barrier_floor(Real threshold) noexcept
{
    return threshold > 0.0 ? kFloor * threshold : kEpsilon;
}

Real Tolerances::step_floor(Real shortest, Real longest) noexcept
{
    return (std::max)(shortest, kEpsilon * longest);
}

Real Tolerances::unmoved(std::span<const Real> point, std::span<const Real> step) noexcept
{
    Real longest = kInfinity;
    for (std::size_t i = 0; i < point.size(); ++i)
    {
        const Real change = std::abs(step[i]);
        if (change > 0.0)
        {
            longest = (std::min)(longest, kEpsilon * std::abs(point[i]) / change);
        }
    }
    return longest;
}

Real Tolerances::gap_floor(Real mu) noexcept
{
    return kEpsilon * mu;
}

Real Tolerances::stationarity_floor(Real gradient) noexcept
{
    return std::isfinite(gradient) ? kEpsilon * gradient : 0.0;
}

Real Tolerances::bound_move(Real bound) noexcept
{
    return kMove * kEpsilon * scale_of(bound);
}

Real Tolerances::pivot_floor(Real small, Real largest) noexcept
{
    return std::isfinite(largest) ? small * largest : 0.0;
}

Real Tolerances::noise(Real magnitude) const noexcept
{
    return std::isfinite(magnitude) ? threshold<Option::FdNoise>() * magnitude : 0.0;
}

Real Tolerances::roundoff(Real magnitude) noexcept
{
    return std::isfinite(magnitude) ? kEpsilon * magnitude : 0.0;
}

Real Tolerances::compounded(Offset roundings) noexcept
{
    const Real share = static_cast<Real>(roundings) * kRoundoff;
    if (!(4.0 * share < 1.0))
    {
        return kInfinity;
    }
    return above(share / (1.0 - 2.0 * share));
}

Real Tolerances::rounding(Real magnitude, Real factors, Offset terms) noexcept
{
    const Offset count = terms + kRoundings;
    const Real underflows = static_cast<Real>(count) + factors;
    const Real charge = compounded(count) * magnitude + underflows * kTiniest;
    return std::isfinite(charge) ? charge : kInfinity;
}

bool Tolerances::agree(Real a, Real b) noexcept
{
    return std::abs(a - b) <= kHalfDigits * (std::min)(std::abs(a), std::abs(b));
}

bool Tolerances::refinable(Real growth) noexcept
{
    return growth * kEpsilon <= kHalfDigits;
}

Real Tolerances::half_digits(Real magnitude) noexcept
{
    return std::isfinite(magnitude) ? kHalfDigits * std::abs(magnitude) : 0.0;
}

bool Tolerances::exceeds(Noisy a, Noisy b) noexcept
{
    return !(a.value - b.value <= a.noise + b.noise);
}

bool Tolerances::same_ratio(Real ratio, Real reference) noexcept
{
    const Real spread = kRatioRoundings * kEpsilon * std::abs(reference);
    return std::isnormal(reference) && std::abs(ratio - reference) <= spread;
}

bool Tolerances::is_integral(Real x) const noexcept
{
    return std::abs(x - std::round(x)) <= inttol_;
}

Band Tolerances::stationarity() const noexcept
{
    return stationarity_;
}

Band Tolerances::complementarity() const noexcept
{
    return complementarity_;
}

Band Tolerances::gap() const noexcept
{
    return gap_;
}

bool Tolerances::within(Real gap, Real scaled_gap, Band band) noexcept
{
    return gap <= band.absolute || scaled_gap <= band.relative;
}

}
