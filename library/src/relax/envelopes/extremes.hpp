#pragma once

#include "expr/analysis/intervals/interval.hpp"
#include "relax/envelopes/row.hpp"

#include <span>

namespace biyos::relax
{

void max_below(std::span<const Interval> children, std::span<Row<1>> rows) noexcept;
void max_above(std::span<const Interval> children, std::span<Row<>, 2> rows) noexcept;
void min_below(std::span<const Interval> children, std::span<Row<>, 2> rows) noexcept;
void min_above(std::span<const Interval> children, std::span<Row<1>> rows) noexcept;

}
