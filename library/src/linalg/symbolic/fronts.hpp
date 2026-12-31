#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/columns/adjacency.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

class Fronts
{
  public:
    Fronts(std::span<const Node> nodes, const Adjacency &graph, const Permutation &order);

    Index size() const noexcept;
    std::span<const Index> rows(Index node) const noexcept;
    std::span<const Index> map(Index node) const noexcept;

  private:
    std::vector<Offset> starts_;
    std::vector<Index> rows_;
    std::vector<Offset> map_starts_;
    std::vector<Index> map_;
};

}
