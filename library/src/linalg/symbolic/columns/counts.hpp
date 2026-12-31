#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/columns/adjacency.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

struct Counts
{
    std::vector<Index> rows;
    std::vector<Index> columns;
};

Counts counts_of(const Adjacency &graph, std::span<const Index> parent);

}
