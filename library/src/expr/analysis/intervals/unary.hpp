#pragma once

#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/node.hpp"

namespace biyos
{

Interval image_of(Operator op, Interval constant, Interval child) noexcept;

}
