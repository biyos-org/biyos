#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/operator.hpp"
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
        std::span<const Real> scales;
    };

    struct Limits
    {
        Real stop;
        Index steps;
    };

    void reserve(Index size, Index steps);
    Index width() const noexcept;
    Index run(const System &system, const Limits &limits, std::span<Real> x, Timing timing);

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
    void combine(Index steps, std::span<Real> x);

    Block work_{0, 0};
    Block basis_{0, 0};
    Block directions_{0, 0};
    Block triangle_{0, 0};
    std::vector<Rotation> rotations_;
    std::vector<Real> weights_;
    std::vector<Real> absolute_;
    std::vector<Real> magnitude_;
};

}
