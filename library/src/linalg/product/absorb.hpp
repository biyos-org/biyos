#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/product/cells.hpp"

#include <span>

namespace biyos::linalg
{

struct Factored
{
    Tile<const Real> l;
    Diagonal d;
    std::span<const Index> rows;
};

struct Absorption
{
    Tile<Real> target;
    std::span<const Factored> sources;
    std::span<const Index> places;
    Index first;
    Index last;
};

void absorb(const Cells &cells, const Absorption &absorption);

}
