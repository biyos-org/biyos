#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/product/absorb.hpp"

namespace biyos::test
{

void naive_update(linalg::Tile<Real> target,
                  linalg::Tile<const Real> l,
                  linalg::Tile<const Real> w);
void naive_schur(linalg::Tile<Real> target, linalg::Tile<const Real> l, linalg::Tile<const Real> w);
void naive_forward(linalg::Tile<const Real> l, linalg::Tile<Real> b);
void naive_backward(linalg::Tile<const Real> l, linalg::Tile<Real> b);
void naive_rows(linalg::Tile<Real> tile, const linalg::Diagonal &d);
void naive_columns(linalg::Tile<Real> tile, const linalg::Diagonal &d);
void naive_extend(linalg::Tile<const Real> child, linalg::Rows map, linalg::Tile<Real> parent);
void naive_absorb(linalg::Tile<Real> target, const linalg::Factored &source, linalg::Rows places);
void naive_gather(linalg::Tile<const Real> from, linalg::Rows rows, linalg::Tile<Real> to);
void naive_scatter(linalg::Tile<const Real> from, linalg::Rows rows, linalg::Tile<Real> to);
void naive_scatter_add(linalg::Tile<const Real> from, linalg::Rows rows, linalg::Tile<Real> to);
void assemble(linalg::Tile<const Real> packed, const linalg::Diagonal &d, linalg::Tile<Real> a);

}
