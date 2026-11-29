#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"

#include <string_view>

namespace biyos::linalg
{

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

  private:
    virtual void do_update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w) = 0;
    virtual void do_schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w) = 0;
};

}
