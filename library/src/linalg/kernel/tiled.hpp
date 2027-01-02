#pragma once

#include "core/env/fault.hpp"
#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/product/absorb.hpp"

#include <cstddef>

namespace biyos::linalg
{

constexpr Index kWide = 256;
constexpr std::size_t kStrips = 4;

std::size_t lanes_of(Shape target) noexcept;

class Tiled final : public Kernel
{
  public:
    Tiled(Kernel &inner, Pool &pool, std::size_t threads) noexcept;

    Capabilities capabilities() const noexcept override;
    std::size_t lanes() const noexcept;

  private:
    struct Bands
    {
        Kernel &inner;
        const Absorption &absorption;
        Index count;
        Fault &fault;

        void operator()(std::size_t band, std::size_t) const noexcept;
        void apply(Index band) const;
    };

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

    void spread(Tile<Real> target, Tile<const Real> l, Tile<const Real> w, bool lower);

    Kernel &inner_;
    Pool &pool_;
    std::size_t threads_;
};

}
