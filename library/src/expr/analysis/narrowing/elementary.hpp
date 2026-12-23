#pragma once

#include "expr/analysis/intervals/interval.hpp"

#include <span>

namespace biyos::narrowing
{

using Function = Interval (*)(Interval) noexcept;

Interval inverted(Interval node, Interval child, Function value, Function inverse) noexcept;
Interval mirrored(Interval node, Interval child, Function value, Function inverse) noexcept;
Interval bisected(Interval node, Interval child, Function value) noexcept;
Interval square(Interval root) noexcept;
Interval principal_tangent(Interval angle) noexcept;
void angle(Interval node, std::span<Interval> operands) noexcept;

}
