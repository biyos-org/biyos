#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"

namespace biyos::linalg
{

Index nonfinite_of(Tile<const Real> a, Index k, Index p) noexcept;
void apply_pivot(Kernel &kernel, Tile<Real> a, Index k, const Diagonal &d, Tile<Real> copies);

}
