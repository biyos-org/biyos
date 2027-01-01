#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

class Residue
{
  public:
    void prepare(Index size, Offset entries);
    void widen(Index width);

    void hold(std::span<const Real> values);
    void keep(Tile<const Real> side);
    Tile<Real> of(const Pattern &pattern, Tile<const Real> solution);

  private:
    std::vector<Real> values_;
    Block side_{0, 1};
    Block rest_{0, 1};
};

}
