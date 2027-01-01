#include "linalg/kernel/blas.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/lapack.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/product/absorb.hpp"

#include <algorithm>
#include <memory>
#include <utility>

namespace biyos::linalg
{

namespace
{

constexpr Index kBlock = 64;
constexpr Real kOne = 1.0;
constexpr Real kMinusOne = -1.0;

void subtract(char transa, char transb, Tile<const Real> a, Tile<const Real> b, Tile<Real> c)
{
    const Index m = c.rows();
    const Index n = c.columns();
    const Index k = transa == kPlain ? a.columns() : a.rows();
    const Index lda = a.stride();
    const Index ldb = b.stride();
    const Index ldc = c.stride();
    dgemm_(&transa,
           &transb,
           &m,
           &n,
           &k,
           &kMinusOne,
           a.data(),
           &lda,
           b.data(),
           &ldb,
           &kOne,
           c.data(),
           &ldc,
           1,
           1);
}

void solve(char transa, Tile<const Real> l, Tile<Real> b)
{
    const Index m = b.rows();
    const Index n = b.columns();
    const Index lda = l.stride();
    const Index ldb = b.stride();
    dtrsm_(&kLeft,
           &kLower,
           &transa,
           &kUnit,
           &m,
           &n,
           &kOne,
           l.data(),
           &lda,
           b.data(),
           &ldb,
           1,
           1,
           1,
           1);
}

void subtract_lower(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    const Index inner = l.columns();
    for (Index c = 0; c < target.columns(); ++c)
    {
        const Index rows = target.rows() - c;
        const Tile<const Real> column = l.part(c, 0, {rows, inner});
        const Tile<const Real> row = w.part(c, 0, {1, inner});
        subtract(kPlain, kTransposed, column, row, target.part(c, c, {rows, 1}));
    }
}

struct Halves
{
    Tile<const Real> diagonal;
    Tile<const Real> below;
    Tile<Real> top;
    Tile<Real> bottom;
};

Halves halves_of(Tile<const Real> l, Tile<Real> b)
{
    const Index p = l.columns();
    const Index rest = l.rows() - p;
    const Index n = b.columns();
    return {.diagonal = l.part(0, 0, {p, p}),
            .below = l.part(p, 0, {rest, p}),
            .top = b.part(0, 0, {p, n}),
            .bottom = b.part(p, 0, {rest, n})};
}

}

Blas::Blas(std::unique_ptr<Kernel> native) : native_(std::move(native))
{
    if (!native_)
    {
        throw Error(ErrorKind::InvalidArgument, "kernel", "blas: no native kernel");
    }
}

Kernel::Capabilities Blas::capabilities() const noexcept
{
    return {.invariant = false, .repeatable = true, .certified = native_->capabilities().certified};
}

void Blas::do_update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    subtract(kPlain, kTransposed, l, w, target);
}

void Blas::do_schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    const Index inner = l.columns();
    for (Index j = 0; j < target.columns(); j += kBlock)
    {
        const Index width = (std::min)(kBlock, target.columns() - j);
        const Index next = j + width;
        const Index below = target.rows() - next;
        const Tile<const Real> l_block = l.part(j, 0, {width, inner});
        const Tile<const Real> w_block = w.part(j, 0, {width, inner});
        subtract_lower(target.part(j, j, {width, width}), l_block, w_block);
        const Tile<const Real> rest = l.part(next, 0, {below, inner});
        subtract(kPlain, kTransposed, rest, w_block, target.part(next, j, {below, width}));
    }
}

void Blas::do_forward(Tile<const Real> l, Tile<Real> b)
{
    const Halves parts = halves_of(l, b);
    solve(kPlain, parts.diagonal, parts.top);
    subtract(kPlain, kPlain, parts.below, parts.top, parts.bottom);
}

void Blas::do_backward(Tile<const Real> l, Tile<Real> b)
{
    const Halves parts = halves_of(l, b);
    subtract(kTransposed, kPlain, parts.below, parts.bottom, parts.top);
    solve(kTransposed, parts.diagonal, parts.top);
}

void Blas::do_divide_rows(Tile<Real> tile, const Diagonal &d)
{
    Unchecked::divide_rows(*native_, tile, d);
}

void Blas::do_divide_columns(Tile<Real> tile, const Diagonal &d)
{
    Unchecked::divide_columns(*native_, tile, d);
}

void Blas::do_extend_add(Tile<const Real> child, Rows map, Tile<Real> parent)
{
    Unchecked::extend_add(*native_, child, map, parent);
}

void Blas::do_absorb(const Absorption &absorption)
{
    Unchecked::absorb(*native_, absorption);
}

void Blas::do_gather(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    Unchecked::gather(*native_, from, rows, to);
}

void Blas::do_scatter(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    Unchecked::scatter(*native_, from, rows, to);
}

void Blas::do_scatter_add(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    Unchecked::scatter_add(*native_, from, rows, to);
}

}
