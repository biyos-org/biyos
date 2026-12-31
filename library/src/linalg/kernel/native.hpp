#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/product/absorb.hpp"
#include "linalg/product/cells.hpp"
#include "linalg/product/widths.hpp"

namespace biyos::linalg
{

class Native final : public Kernel
{
  public:
    Capabilities capabilities() const noexcept override;

  private:
    void do_update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w) override;
    void do_schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w) override;
    void do_forward(Tile<const Real> l, Tile<Real> b) override;
    void do_backward(Tile<const Real> l, Tile<Real> b) override;
    void do_divide_rows(Tile<Real> tile, const Diagonal &d) override;
    void do_divide_columns(Tile<Real> tile, const Diagonal &d) override;
    void do_extend_add(Tile<const Real> child, Rows map, Tile<Real> parent) override;
    void do_absorb(const Absorption &absorption) override;
    void do_gather(Tile<const Real> from, Rows rows, Tile<Real> to) override;
    void do_scatter(Tile<const Real> from, Rows rows, Tile<Real> to) override;
    void do_scatter_add(Tile<const Real> from, Rows rows, Tile<Real> to) override;

    const Cells *cells_ = &widest();
};

}
