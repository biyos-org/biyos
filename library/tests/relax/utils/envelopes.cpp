#include "envelopes.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "curves.hpp"
#include "exact.hpp"
#include "expr/analysis/curvature/outline.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "margin.hpp"
#include "random.hpp"
#include "relax/envelopes/row.hpp"
#include "relax/envelopes/unary/unary.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace
{

using biyos::Interval;
using biyos::Real;
using biyos::relax::Row;
using biyos::relax::UnaryEnvelope;
using biyos::test::Exact;
using biyos::test::Sample;

constexpr Interval kNear{-4.0, 4.0};
constexpr std::size_t kScales = 20;
constexpr int kGrid = 200;
constexpr int kHalvings = 24;

std::vector<Real> places_in(Interval box)
{
    std::vector<Real> places;
    for (int k = 0; k <= kGrid; ++k)
    {
        places.push_back(std::lerp(box.lower(), box.upper(), static_cast<Real>(k) / kGrid));
    }
    for (int k = 1; k <= kHalvings; ++k)
    {
        places.push_back(std::lerp(box.lower(), box.upper(), std::ldexp(1.0, -k)));
        places.push_back(std::lerp(box.upper(), box.lower(), std::ldexp(1.0, -k)));
    }
    std::ranges::sort(places);
    return places;
}

}

UnaryEnvelope biyos::test::envelope_of(const Curve &curve, Interval box)
{
    return relax::unary_envelope(curve.op, curve.exponent, box);
}

Interval biyos::test::domain_of(const Curve &curve)
{
    return outline_of(curve.op, curve.exponent).domain().closure;
}

Interval biyos::test::draw_span(const Curve &curve, Engine &engine)
{
    const Interval reach = meet(domain_of(curve), kNear);
    const Real width = reach.upper() - reach.lower();
    const bool from_end = pick(engine, 4) == 0;
    const Real lower = from_end ? reach.lower() : reach.lower() + width * unit(engine);
    const Real length = std::ldexp(width, -static_cast<int>(pick(engine, kScales)));
    return {lower, (std::min)(lower + length, reach.upper())};
}

std::vector<Sample> biyos::test::graph_over(const Curve &curve, Interval box)
{
    Function function(curve);
    std::vector<Sample> samples;
    for (const Real x : box.is_empty() ? std::vector<Real>{} : places_in(box))
    {
        const Real value = function.at(x);
        if (std::isfinite(value))
        {
            samples.push_back({x, value});
        }
    }
    return samples;
}

std::vector<Row<1>> biyos::test::rows_of(const UnaryEnvelope &envelope)
{
    std::vector<Row<1>> rows;
    for (const Row<1> &row :
         {envelope.below[0], envelope.below[1], envelope.above[0], envelope.above[1]})
    {
        if (!is_free(row))
        {
            rows.push_back(row);
        }
    }
    return rows;
}

bool biyos::test::has_curve(const UnaryEnvelope &envelope)
{
    return bounded(envelope.curve.lower()) || bounded(envelope.curve.upper());
}

Exact biyos::test::margin_at(const Row<1> &row, const Sample &at, Term allowance)
{
    return margin_of(row, {at.value, 1.0}, {at.x}, allowance);
}

bool biyos::test::admits_all(const Row<1> &row, std::span<const Sample> samples)
{
    const auto inside = [&row](const Sample &sample)
    { return admits(row, {sample.value, 1.0}, {sample.x}); };
    return std::ranges::all_of(samples, inside);
}

Real biyos::test::steepness(std::span<const Sample> samples)
{
    Real steepest = 0.0;
    for (std::size_t k = 1; k < samples.size(); ++k)
    {
        const Real width = samples[k].x - samples[k - 1].x;
        const Real rise = std::fabs(samples[k].value - samples[k - 1].value);
        steepest = width > 0.0 ? (std::max)(steepest, rise / width) : steepest;
    }
    return steepest;
}

bool biyos::test::touches(const Row<1> &row, const Sample &at, std::span<const Sample> samples)
{
    Real size = (std::fabs(row.coefficients[0]) + steepness(samples)) * std::fabs(at.x);
    for (const Sample &sample : samples)
    {
        size = (std::max)(size, std::fabs(sample.value));
    }
    return margin_at(row, at, {kSlack, size}).sign() <= 0;
}
