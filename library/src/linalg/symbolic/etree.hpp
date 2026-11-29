#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/adjacency.hpp"

#include <vector>

namespace biyos::linalg::symbolic
{

std::vector<Index> elimination_tree(const Adjacency &graph);

}
