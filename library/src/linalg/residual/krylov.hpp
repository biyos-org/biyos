#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/judge.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/vectors.hpp"
#include "linalg/sparse/block.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Krylov
{
  public:
    struct System
    {
        const Operator &a;
        const Inverse &inverse;
        std::span<const Real> residual;
        const Judge &judge;
    };

    void reserve(Index size, Index steps);
    Index width() const noexcept;
    Index run(const System &system, Index steps, std::span<Real> x, Timing timing);

  private:
    struct Rotation
    {
        Real cosine;
        Real sine;
    };

    Real begin(const System &system);
    void append(Index step, Real norm);
    Real expand(const System &system, Index step, Timing timing);
    Real orthogonalise(Index step);
    Real reduce(Index step, Real rest);
    void rotate(Index step, Real pivot, Real rest);
    void advance(Index step, std::span<const Real> units);
    void combine(Index steps, std::span<Real> x);

    Block work_{0, 0};
    Vectors basis_;
    Vectors directions_;
    Block triangle_{0, 0};
    std::vector<Rotation> rotations_;
    std::vector<Real> weights_;
    std::vector<Real> magnitude_;
    std::vector<Real> residual_;
};

}
