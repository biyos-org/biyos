#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"

namespace biyos::linalg
{

[[nodiscard]] bool cholesky(Tile<const Real> a, Tile<Real> lower);

}
