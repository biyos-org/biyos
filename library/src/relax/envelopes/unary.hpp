#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/node.hpp"
#include "relax/envelopes/row.hpp"

#include <array>
#include <optional>

namespace biyos::relax
{

struct UnaryEnvelope
{
    std::array<Row<1>, 2> below{};
    std::array<Row<1>, 2> above{};
    Interval curve = Interval::entire();
    std::optional<Real> branch{};
};

struct Places
{
    int below = 0;
    int above = 0;
    bool curve = false;
};

UnaryEnvelope unary_envelope(Operator op, Real constant, Interval box) noexcept;
Row<1> unary_tangent(Operator op, Real constant, Interval box, Real at) noexcept;
Places places_of(Operator op, Real constant) noexcept;

}
