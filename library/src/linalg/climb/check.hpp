#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/climb/drift.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/numeric/solve/substitution.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/shelves/shelves.hpp"

#include <optional>
#include <vector>

namespace biyos::linalg
{

struct Attempt
{
    Shelves &shelves;
    Job &job;
    Symmetric matrix;
    numeric::Substitution &substitution;
    Timing timing;
};

struct Verdict
{
    std::optional<Real> drift;
    Index solves;
};

class Check
{
  public:
    void prepare(Index size, int seed);

    Verdict of(const Attempt &attempt);
    void remember() noexcept;
    void recall() noexcept;

  private:
    Real measured(const Attempt &attempt);
    bool singular(const Attempt &attempt);
    Real cleared(Tile<Real> trial, const Attempt &attempt);

    Drift drift_;
    std::vector<Index> zeros_;
};

}
