#pragma once

#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"

#include <span>
#include <vector>

namespace biyos
{

void defined_nodes(const Graph &graph, std::span<const Interval> nodes, std::vector<bool> &defined);

}
