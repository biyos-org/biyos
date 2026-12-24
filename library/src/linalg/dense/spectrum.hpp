#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"

#include <vector>

namespace biyos::linalg
{

struct Spectrum
{
    Block matrix;
    std::vector<Real> values;
    std::vector<Real> reals;
    std::vector<Index> indices;
    std::vector<Index> support;
};

Spectrum spectrum_for(Index n);
[[nodiscard]] bool eigenvalues(Tile<const Real> a, Spectrum &spectrum);

}
