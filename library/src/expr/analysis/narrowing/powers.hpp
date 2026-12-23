#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"

#include <span>

namespace biyos::narrowing
{

Interval constant_power(Interval node, Real exponent, Interval base) noexcept;
Interval sign_power(Interval node, Real exponent, Interval base) noexcept;
void power(Interval node, std::span<Interval> operands) noexcept;

}
