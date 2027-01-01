#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/solve/work.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/forest.hpp"

#include <span>

namespace biyos::linalg::numeric
{

struct Factors
{
    const symbolic::Tree &tree;
    const symbolic::Children &children;
    const Store &store;
};

class Sweep
{
  public:
    Sweep(const Factors &factors, Kernel &kernel, Work &work);

    void forward(Tile<Real> block, const Timing &timing);
    void divide(Tile<Real> block, const Timing &timing);
    void backward(Tile<Real> block, const Timing &timing);

  private:
    void place(std::span<const Index> rows);
    void load(Index node, Tile<const Real> block, Tile<Real> front);
    Offset incoming(Index node, Index width) const;
    void gather(Index node, Offset base, Tile<Real> front);
    Offset push(Offset base, Tile<const Real> contribution);

    Factors factors_;
    Kernel &kernel_;
    Work &work_;
};

}
