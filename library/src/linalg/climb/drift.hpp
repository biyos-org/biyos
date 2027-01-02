#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/sparse/block.hpp"

#include <random>
#include <span>
#include <vector>

namespace biyos::linalg
{

class Drift
{
  public:
    void prepare(Index size, int seed);

    Tile<Real> pose(const Symmetric &matrix, std::span<const Real> scale);
    Tile<Real> repose(const Symmetric &matrix, std::span<const Real> scale);
    void observe(std::span<const Real> scale);
    Real norm() const noexcept;
    Real strain(const Symmetric &matrix, std::span<const Real> scale, Real largest);
    void remember() noexcept;
    void recall() noexcept;

  private:
    void apply(const Symmetric &matrix, std::span<const Real> scale, std::span<const Real> x);

    std::mt19937_64 engine_;
    std::mt19937_64 former_;
    std::vector<Real> probe_;
    std::vector<Real> error_;
    std::vector<Real> scaled_;
    Block trial_{0, 1};
};

}
