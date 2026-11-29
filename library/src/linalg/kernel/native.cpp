#include "linalg/kernel/native.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"

#include <span>

namespace biyos::linalg
{

namespace
{

void subtract(Tile<Real> target, Tile<const Real> l, Tile<const Real> w, Index j, Index first)
{
    const std::span<Real> column = target.column(j);
    for (Index k = 0; k < l.columns(); ++k)
    {
        const std::span<const Real> lk = l.column(k);
        const Real wjk = w.at(j, k);
        for (Index i = first; i < target.rows(); ++i)
        {
            column[to_size(i)] -= lk[to_size(i)] * wjk;
        }
    }
}

}

Kernel::Capabilities Native::capabilities() const noexcept
{
    return {.invariant = true, .repeatable = true};
}

void Native::do_update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    for (Index j = 0; j < target.columns(); ++j)
    {
        subtract(target, l, w, j, 0);
    }
}

void Native::do_schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    for (Index j = 0; j < target.columns(); ++j)
    {
        subtract(target, l, w, j, j);
    }
}

}
