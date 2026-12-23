#pragma once

#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/logic.hpp"

#include <span>

namespace biyos::narrowing
{

Interval decision(Interval condition) noexcept;
void comparison(Interval node,
                const Tolerances &tolerances,
                Comparison compare,
                std::span<Interval> operands) noexcept;
void branches(Interval node, std::span<Interval> operands) noexcept;

}
