#pragma once

#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/points.hpp"

namespace biyos::narrowing
{

Interval piecewise(Interval node, const PiecewiseLinear &pwl, Interval child) noexcept;

}
