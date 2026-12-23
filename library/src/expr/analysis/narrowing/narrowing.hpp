#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"

#include <cstddef>
#include <span>

namespace biyos
{

std::size_t narrowing_space(const Graph &graph) noexcept;
void narrow_children(const Graph &graph,
                     Offset node,
                     const Tolerances &tolerances,
                     std::span<Interval> nodes,
                     std::span<Interval> workspace);

}
