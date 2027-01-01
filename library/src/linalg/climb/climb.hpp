#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/climb/check.hpp"
#include "linalg/climb/ladder.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/numeric/solve/residue.hpp"
#include "linalg/numeric/solve/substitution.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/merge.hpp"

namespace biyos::linalg
{

class Climb
{
  public:
    void prepare(const Pattern &pattern, const symbolic::Tree &tree, int seed);

    void run(const Attempt &attempt);
    void solve(const Pattern &pattern,
               Tile<Real> block,
               Target target,
               numeric::Substitution &substitution,
               const Timing &timing);

  private:
    void settle();
    bool strict(const Attempt &attempt, Offset quota);
    bool rise(const Attempt &attempt);
    Offset solving_of(const numeric::Store &store) const noexcept;

    Ladder ladder_;
    Check check_;
    numeric::Residue residue_;
    symbolic::Costs costs_;
    Offset planned_ = 0;
    Offset solving_ = 0;
    Index sides_ = 0;
    Index passes_ = 0;
    Index corrections_ = 0;
};

}
