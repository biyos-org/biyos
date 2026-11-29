#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"

namespace biyos::linalg
{

Index nonfinite_of(Tile<const Real> a, Index k, Index p) noexcept;

}
