#include "linalg/kernel/native.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"

#include <algorithm>
#include <span>

namespace biyos::linalg
{

namespace
{

struct Inverse
{
    Real first;
    Real second;
    Real scale;
};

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

Inverse inverse_of(const Diagonal &d, Index k)
{
    const Real below = d.below[to_size(k)];
    const Real first = d.main[to_size(k + 1)] / below;
    const Real second = d.main[to_size(k)] / below;
    return {.first = first, .second = second, .scale = 1.0 / ((first * second - 1.0) * below)};
}

void divide_pair(const Inverse &inverse, Real &x, Real &y)
{
    const Real u = x;
    const Real v = y;
    x = inverse.scale * (inverse.first * u - v);
    y = inverse.scale * (inverse.second * v - u);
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

void Native::do_divide_rows(Tile<Real> tile, const Diagonal &d)
{
    Index k = 0;
    for (const Index size : d.sizes)
    {
        if (size == 1)
        {
            const Real pivot = d.main[to_size(k)];
            for (Real &value : tile.column(k))
            {
                value /= pivot;
            }
        }
        else
        {
            const Inverse inverse = inverse_of(d, k);
            for (Index i = 0; i < tile.rows(); ++i)
            {
                divide_pair(inverse, tile.at(i, k), tile.at(i, k + 1));
            }
        }
        k += size;
    }
}

void Native::do_divide_columns(Tile<Real> tile, const Diagonal &d)
{
    Index k = 0;
    for (const Index size : d.sizes)
    {
        if (size == 1)
        {
            const Real pivot = d.main[to_size(k)];
            for (Index c = 0; c < tile.columns(); ++c)
            {
                tile.at(k, c) /= pivot;
            }
        }
        else
        {
            const Inverse inverse = inverse_of(d, k);
            for (Index c = 0; c < tile.columns(); ++c)
            {
                divide_pair(inverse, tile.at(k, c), tile.at(k + 1, c));
            }
        }
        k += size;
    }
}

void Native::do_extend_add(Tile<const Real> child, Rows map, Tile<Real> parent)
{
    for (Index j = 0; j < child.columns(); ++j)
    {
        const Index s = map[to_size(j)];
        for (Index i = j; i < child.rows(); ++i)
        {
            const Index r = map[to_size(i)];
            parent.at((std::max)(r, s), (std::min)(r, s)) += child.at(i, j);
        }
    }
}

void Native::do_gather(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    for (Index c = 0; c < to.columns(); ++c)
    {
        for (Index i = 0; i < to.rows(); ++i)
        {
            to.at(i, c) = from.at(rows[to_size(i)], c);
        }
    }
}

void Native::do_scatter(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    for (Index c = 0; c < from.columns(); ++c)
    {
        for (Index i = 0; i < from.rows(); ++i)
        {
            to.at(rows[to_size(i)], c) = from.at(i, c);
        }
    }
}

void Native::do_scatter_add(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    for (Index c = 0; c < from.columns(); ++c)
    {
        for (Index i = 0; i < from.rows(); ++i)
        {
            to.at(rows[to_size(i)], c) += from.at(i, c);
        }
    }
}

}
