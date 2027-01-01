#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"

#include <vector>

namespace biyos::linalg
{

class Exchanges
{
  public:
    void prepare(Index largest);
    void start();
    void defer(Tile<Real> front, Index i, Index j, Index columns);
    void settle(Tile<Real> front);

  private:
    struct Exchange
    {
        Index i;
        Index j;
        Index columns;
    };

    std::vector<Exchange> waiting_;
};

}
