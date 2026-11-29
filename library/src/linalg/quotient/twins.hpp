#pragma once

#include "core/numbers.hpp"
#include "linalg/quotient/graph.hpp"
#include "linalg/quotient/marks.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::linalg::quotient
{

struct Merge
{
    Index into;
    Index from;
};

class Twins
{
  public:
    void prepare(Index size);
    void add(Index node, Offset hash) noexcept;
    std::span<const Merge> find(const Graph &graph, std::span<const Index> nodes);

  private:
    void claim(const Graph &graph, Index head);
    void scan(const Graph &graph, Index node);
    bool alike(const Graph &graph, Index a, Index b) const;

    Marks same_;
    std::vector<Index> heads_;
    std::vector<Index> next_;
    std::vector<Index> bucket_;
    std::vector<Merge> merges_;
    std::size_t found_ = 0;
};

}
