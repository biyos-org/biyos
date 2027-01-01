#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/product/absorb.hpp"

#include <span>
#include <string_view>

namespace biyos::linalg
{

constexpr Index kTile = 64;

using Rows = std::span<const Index>;

class Kernel : public Brick
{
  public:
    static constexpr std::string_view kRole = "kernel";
    static constexpr Option kOption = Option::LinalgKernel;

    struct Capabilities
    {
        bool invariant;
        bool repeatable;
        bool certified = false;
    };

    virtual Capabilities capabilities() const noexcept = 0;

    void update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w);
    void schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w);
    void forward(Tile<const Real> l, Tile<Real> b);
    void backward(Tile<const Real> l, Tile<Real> b);
    void divide_rows(Tile<Real> tile, const Diagonal &d);
    void divide_columns(Tile<Real> tile, const Diagonal &d);
    void extend_add(Tile<const Real> child, Rows map, Tile<Real> parent);
    void absorb(Tile<Real> target, std::span<const Factored> sources, Rows places);
    void gather(Tile<const Real> from, Rows rows, Tile<Real> to);
    void scatter(Tile<const Real> from, Rows rows, Tile<Real> to);
    void scatter_add(Tile<const Real> from, Rows rows, Tile<Real> to);

  protected:
    struct Unchecked
    {
        static void update(Kernel &kernel,
                           Tile<Real> target,
                           Tile<const Real> l,
                           Tile<const Real> w);
        static void schur(Kernel &kernel,
                          Tile<Real> target,
                          Tile<const Real> l,
                          Tile<const Real> w);
        static void forward(Kernel &kernel, Tile<const Real> l, Tile<Real> b);
        static void backward(Kernel &kernel, Tile<const Real> l, Tile<Real> b);
        static void divide_rows(Kernel &kernel, Tile<Real> tile, const Diagonal &d);
        static void divide_columns(Kernel &kernel, Tile<Real> tile, const Diagonal &d);
        static void extend_add(Kernel &kernel, Tile<const Real> child, Rows map, Tile<Real> parent);
        static void absorb(Kernel &kernel, const Absorption &absorption);
        static void gather(Kernel &kernel, Tile<const Real> from, Rows rows, Tile<Real> to);
        static void scatter(Kernel &kernel, Tile<const Real> from, Rows rows, Tile<Real> to);
        static void scatter_add(Kernel &kernel, Tile<const Real> from, Rows rows, Tile<Real> to);
    };

  private:
    virtual void do_update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w) = 0;
    virtual void do_schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w) = 0;
    virtual void do_forward(Tile<const Real> l, Tile<Real> b) = 0;
    virtual void do_backward(Tile<const Real> l, Tile<Real> b) = 0;
    virtual void do_divide_rows(Tile<Real> tile, const Diagonal &d) = 0;
    virtual void do_divide_columns(Tile<Real> tile, const Diagonal &d) = 0;
    virtual void do_extend_add(Tile<const Real> child, Rows map, Tile<Real> parent) = 0;
    virtual void do_absorb(const Absorption &absorption) = 0;
    virtual void do_gather(Tile<const Real> from, Rows rows, Tile<Real> to) = 0;
    virtual void do_scatter(Tile<const Real> from, Rows rows, Tile<Real> to) = 0;
    virtual void do_scatter_add(Tile<const Real> from, Rows rows, Tile<Real> to) = 0;
};

}
