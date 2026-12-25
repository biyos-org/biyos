#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Spectrum
{
  public:
    explicit Spectrum(Index n);
    Spectrum(const Spectrum &) = delete;
    Spectrum &operator=(const Spectrum &) = delete;

    std::span<const Real> values() const noexcept;

  private:
    friend bool eigenvalues(Tile<const Real> a, Spectrum &spectrum);

    Block matrix_;
    std::vector<Real> values_;
    std::vector<Real> reals_;
    std::vector<Index> indices_;
    std::vector<Index> support_;
};

[[nodiscard]] bool eigenvalues(Tile<const Real> a, Spectrum &spectrum);

}
