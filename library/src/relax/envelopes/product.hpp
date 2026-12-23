#pragma once

#include "expr/analysis/intervals/interval.hpp"
#include "relax/envelopes/row.hpp"

#include <array>

namespace biyos::relax
{

struct ProductEnvelope
{
    std::array<Row<2>, 2> below;
    std::array<Row<2>, 2> above;
};

ProductEnvelope product_envelope(Interval x, Interval y) noexcept;

}
