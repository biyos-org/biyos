#pragma once

#include "expr/analysis/intervals/interval.hpp"

namespace biyos::narrowing
{

Interval sine(Interval node, Interval child) noexcept;
Interval cosine(Interval node, Interval child) noexcept;
Interval tangent(Interval node, Interval child) noexcept;

}
