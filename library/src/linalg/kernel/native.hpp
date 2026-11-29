#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"

namespace biyos::linalg
{

class Native final : public Kernel
{
  public:
    Capabilities capabilities() const noexcept override;

  private:
    void do_update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w) override;
    void do_schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w) override;
    void do_divide_rows(Tile<Real> tile, const Diagonal &d) override;
    void do_divide_columns(Tile<Real> tile, const Diagonal &d) override;
};

}
