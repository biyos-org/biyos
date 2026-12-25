#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "curves.hpp"
#include "exact.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "random.hpp"
#include "relax/envelopes/row.hpp"
#include "relax/envelopes/unary/unary.hpp"

#include <span>
#include <vector>

namespace biyos::test
{

inline constexpr Real kSlack = 4.0 * kLibmSteps * kEpsilon;

struct Sample
{
    Real x;
    Real value;
};

relax::UnaryEnvelope envelope_of(const Curve &curve, Interval box);
Interval domain_of(const Curve &curve);
Interval draw_span(const Curve &curve, Engine &engine);
std::vector<Sample> graph_over(const Curve &curve, Interval box);
std::vector<relax::Row<1>> rows_of(const relax::UnaryEnvelope &envelope);
bool has_curve(const relax::UnaryEnvelope &envelope);
Exact margin_at(const relax::Row<1> &row, const Sample &at, Term allowance = {});
bool admits_all(const relax::Row<1> &row, std::span<const Sample> samples);
Real steepness(std::span<const Sample> samples);
bool touches(const relax::Row<1> &row, const Sample &at, std::span<const Sample> samples);

}
