#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

struct Extent
{
    Index front;
    Offset held;
};

Extent extent_of(std::span<const symbolic::Node> nodes, const symbolic::Children &children);
Extent extent_of(const Store &store, const symbolic::Children &children);

class Work
{
  public:
    void reserve(Index size, const Extent &extent, Index width);
    bool grow(const Extent &extent, Index width);

    Tile<Real> front(Index rows, Index width);
    Tile<Real> held(Offset at, Index rows, Index width);
    std::span<Index> map(Index size);
    std::span<Index> position() noexcept;

  private:
    std::vector<Real> front_;
    std::vector<Real> held_;
    std::vector<Index> map_;
    std::vector<Index> position_;
};

}
