#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"

#include <span>
#include <string_view>

namespace biyos::linalg
{

struct Diagonal
{
    std::span<const Real> main;
    std::span<const Real> below;
    std::span<const Index> sizes;
};

class Kernel : public Brick
{
  public:
    static constexpr std::string_view kRole = "kernel";

    struct Capabilities
    {
        bool invariant;
        bool repeatable;
    };

    virtual Capabilities capabilities() const noexcept = 0;

    void update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w);
    void schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w);
    void divide_rows(Tile<Real> tile, const Diagonal &d);
    void divide_columns(Tile<Real> tile, const Diagonal &d);

  private:
    virtual void do_update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w) = 0;
    virtual void do_schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w) = 0;
    virtual void do_divide_rows(Tile<Real> tile, const Diagonal &d) = 0;
    virtual void do_divide_columns(Tile<Real> tile, const Diagonal &d) = 0;
};

}
