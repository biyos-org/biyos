#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/solve/cut.hpp"
#include "linalg/numeric/solve/work.hpp"
#include "linalg/numeric/store.hpp"

namespace biyos::linalg::numeric
{

struct Factors
{
    const Store &store;
    const Cut &cut;
};

struct Passes
{
    bool lower = false;
    bool diagonal = false;
    bool upper = false;
};

class Sweep
{
  public:
    Sweep(const Factors &factors, Kernel &kernel, Work &work);

    void run(Tile<Real> block, const Passes &passes, const Timing &timing);
    void forward(Index part, Tile<Real> block);
    void backward(Index part, Tile<Real> block, const Passes &passes);

  private:
    void receive(Index node, Tile<Real> sums);
    void eliminate(Index node, Tile<Real> block, Tile<Real> sums);
    void hold(Index part, Tile<Real> sums);
    void substitute(Index node, Tile<Real> block, const Passes &passes);
    void divide(Index node, Tile<Real> pivots);
    void divide(Tile<Real> block);

    Factors factors_;
    Kernel &kernel_;
    Work &work_;
};

}
