#pragma once

#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/points.hpp"
#include "relax/envelopes/row.hpp"

#include <cstddef>
#include <span>

namespace biyos::relax
{

std::size_t most_edges(const PiecewiseLinear &pwl, Interval box) noexcept;

std::size_t piecewise_below(const PiecewiseLinear &pwl,
                            Interval box,
                            std::span<Row<1>> rows) noexcept;
std::size_t piecewise_above(const PiecewiseLinear &pwl,
                            Interval box,
                            std::span<Row<1>> rows) noexcept;

}
