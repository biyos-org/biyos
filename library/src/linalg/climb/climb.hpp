#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/climb/check.hpp"
#include "linalg/climb/ladder.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/numeric/pass.hpp"
#include "linalg/numeric/solve/residue.hpp"
#include "linalg/numeric/solve/substitution.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/merge.hpp"

#include <optional>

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
    void remember() noexcept;
    void recall() noexcept;

  private:
    struct Memory
    {
        Ladder ladder;
        std::optional<symbolic::Load> load;
        Index sides = 0;
        Index passes = 0;
    };

    void settle();
    bool strict(const Attempt &attempt, const numeric::Quota &quota);
    bool rise(const Attempt &attempt);
    symbolic::Load load_of(const Shelves &shelves) const noexcept;

    Memory memory_;
    Memory former_;
    Check check_;
    numeric::Residue residue_;
    symbolic::Load planned_;
    Index corrections_ = 0;
};

}
