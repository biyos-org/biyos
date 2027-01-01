#pragma once

#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos
{

bool skips(Interval condition, std::size_t branch) noexcept;
void defined_nodes(const Graph &graph, std::span<const Interval> nodes, std::vector<bool> &defined);

}
