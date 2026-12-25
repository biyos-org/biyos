#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"

#include <span>

namespace biyos
{

std::span<const Interval> partials_over(const Graph &graph,
                                        Offset node,
                                        std::span<const Interval> nodes,
                                        std::span<Interval> workspace) noexcept;

}
