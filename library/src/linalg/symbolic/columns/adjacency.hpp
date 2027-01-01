#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

class Adjacency
{
  public:
    Adjacency(const Pattern &pattern, std::span<const Index> inverse);

    Index size() const noexcept;
    std::span<const Index> neighbours(Index node) const noexcept;

  private:
    std::vector<Offset> starts_;
    std::vector<Index> neighbours_;
};

}
