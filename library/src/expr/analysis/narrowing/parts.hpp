#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"

#include <span>

namespace biyos::narrowing
{

constexpr Interval kZero = Interval::point(0.0);
constexpr Interval kNonpositive{-kInfinity, 0.0};
constexpr Interval kNonnegative{0.0, kInfinity};

bool apart(Interval left, Interval right) noexcept;
Interval backed(Interval part, Interval image, Interval node) noexcept;
Interval cofactor(Interval product, Interval factor, Interval child) noexcept;
Interval cofactor(Interval product, Real factor, Interval child) noexcept;
void collapse(std::span<Interval> operands) noexcept;

}
