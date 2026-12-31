#pragma once

#include "core/numbers.hpp"
#include "core/timing/interrupt.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/product/absorb.hpp"

#include <atomic>
#include <mutex>
#include <vector>

namespace biyos::test
{

class Spy final : public linalg::Kernel
{
  public:
    explicit Spy(bool faulty) noexcept;
    explicit Spy(Interrupt &interrupt) noexcept;

    Capabilities capabilities() const noexcept override;
    Index products() const;
    Index absorptions() const;
    Index widest() const;
    Index above(Index floor) const;

  private:
    using Diagonal = linalg::Diagonal;
    using Rows = linalg::Rows;
    template <typename T> using Tile = linalg::Tile<T>;

    void note(Index width);
    void spring();
    void do_update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w) override;
    void do_schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w) override;
    void do_forward(Tile<const Real> l, Tile<Real> b) override;
    void do_backward(Tile<const Real> l, Tile<Real> b) override;
    void do_divide_rows(Tile<Real> tile, const Diagonal &d) override;
    void do_divide_columns(Tile<Real> tile, const Diagonal &d) override;
    void do_extend_add(Tile<const Real> child, Rows map, Tile<Real> parent) override;
    void do_absorb(const linalg::Absorption &absorption) override;
    void do_gather(Tile<const Real> from, Rows rows, Tile<Real> to) override;
    void do_scatter(Tile<const Real> from, Rows rows, Tile<Real> to) override;
    void do_scatter_add(Tile<const Real> from, Rows rows, Tile<Real> to) override;

    linalg::Native native_;
    std::atomic<bool> armed_;
    Interrupt *interrupt_ = nullptr;
    mutable std::mutex mutex_;
    std::vector<Index> widths_;
    Index absorptions_ = 0;
};

}
