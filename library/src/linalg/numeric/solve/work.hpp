#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/numeric/solve/cut.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/symbolic/assembly.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

struct Extent
{
    Index front;
    Offset held;
};

class Work
{
  public:
    Extent place(std::span<const symbolic::Node> nodes, const Cut &cut);
    Extent place(const Store &store, const Cut &cut);
    void reserve(Index size, const Extent &extent, Index width);
    bool grow(const Extent &extent, Index width);

    Tile<Real> sums(Index width);
    Tile<Real> front(Index rows, Index width);
    Tile<Real> held(Index part, Index width);

  private:
    Index size_ = 0;
    std::vector<Offset> starts_{0};
    std::vector<Real> sums_;
    std::vector<Real> front_;
    std::vector<Real> held_;
};

}
