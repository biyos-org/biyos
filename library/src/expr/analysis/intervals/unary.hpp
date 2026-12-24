#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/node.hpp"

namespace biyos
{

Interval image_of(Operator op, Real constant, Interval child) noexcept;

}
