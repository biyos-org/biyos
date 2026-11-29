#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"

namespace biyos::linalg
{

void interchange(Tile<Real> lower, Index i, Index j);

}
