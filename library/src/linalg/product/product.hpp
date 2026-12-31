#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/product/cells.hpp"

namespace biyos::linalg
{

struct Product
{
    Tile<Real> target;
    Tile<const Real> l;
    Tile<const Real> w;
    bool lower;
};

void subtract(const Cells &cells, const Product &product) noexcept;

}
