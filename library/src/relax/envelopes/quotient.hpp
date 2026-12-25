#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "relax/envelopes/row.hpp"

#include <array>
#include <optional>

namespace biyos::relax
{

struct QuotientEnvelope
{
    std::array<Row<2>, 2> below{};
    std::array<Row<2>, 2> above{};
    std::optional<Real> branch{};
};

struct Affine
{
    Real slope;
    Real constant;
};

struct RatioEnvelope
{
    Row<1> below;
    Row<1> above;
};

QuotientEnvelope quotient_envelope(Interval w, Interval y) noexcept;
RatioEnvelope ratio_envelope(Affine top, Affine bottom, Interval reciprocal) noexcept;

}
