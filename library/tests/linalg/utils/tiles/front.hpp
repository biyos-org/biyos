#pragma once

#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/sparse/block.hpp"
#include "tiles/tiles.hpp"

#include <vector>

namespace biyos::test
{

linalg::Block packed_of(Engine &engine, const Pivots &pivots, Index n);
Pivots eliminate(linalg::Kernel &kernel, linalg::Tile<Real> a, const std::vector<Index> &sizes);

}
