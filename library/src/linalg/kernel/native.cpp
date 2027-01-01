#include "linalg/kernel/native.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/product/absorb.hpp"
#include "linalg/product/product.hpp"
#include "linalg/vector/dot.hpp"

#include <algorithm>
#include <cstddef>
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

constexpr Index kFused = 4;

struct Pivots
{
    Index start;
    Index stop;
};

void subtract_column(Tile<const Real> l, Index j, Index stop, std::span<Real> x) noexcept
{
    const std::span<const Real> lj = l.column(j);
    const Real y = x[to_size(j)];
    for (Index i = j + 1; i < stop; ++i)
    {
        x[to_size(i)] -= lj[to_size(i)] * y;
    }
}

void eliminate(Tile<const Real> l, const Pivots &pivots, std::span<Real> x) noexcept
{
    for (Index j = pivots.start; j < pivots.stop; ++j)
    {
        subtract_column(l, j, pivots.stop, x);
    }
}

void subtract_fused(Tile<const Real> l, Index start, std::span<Real> x) noexcept
{
    const std::size_t stop = to_size(start + kFused);
    const std::span<const Real> l0 = l.column(start).subspan(stop);
    const std::span<const Real> l1 = l.column(start + 1).subspan(stop);
    const std::span<const Real> l2 = l.column(start + 2).subspan(stop);
    const std::span<const Real> l3 = l.column(start + 3).subspan(stop);
    const std::span<const Real> y = x.subspan(to_size(start));
    const std::span<Real> below = x.subspan(stop);
    const Real y0 = y[0];
    const Real y1 = y[1];
    const Real y2 = y[2];
    const Real y3 = y[3];
    for (std::size_t i = 0; i < below.size(); ++i)
    {
        below[i] = (((below[i] - l0[i] * y0) - l1[i] * y1) - l2[i] * y2) - l3[i] * y3;
    }
}

void subtract_below(Tile<const Real> l, const Pivots &pivots, std::span<Real> x) noexcept
{
    const std::span<const Real> below = x.subspan(to_size(pivots.stop));
    for (Index j = pivots.start; j < pivots.stop; ++j)
    {
        x[to_size(j)] -= dot(l.column(j).subspan(to_size(pivots.stop)), below);
    }
}

void substitute(Tile<const Real> l, const Pivots &pivots, Index end, std::span<Real> x) noexcept
{
    for (Index j = pivots.stop - 1; j >= pivots.start; --j)
    {
        const std::size_t next = to_size(j) + 1;
        const std::size_t size = to_size(end) - next;
        x[to_size(j)] -= dot(l.column(j).subspan(next, size), x.subspan(next, size));
    }
}

void substitute_blocks(Tile<const Real> l, std::span<Real> x) noexcept
{
    for (Index stop = l.columns(); stop > 0;)
    {
        const Index start = (stop - 1) / kTile * kTile;
        subtract_below(l, {.start = start, .stop = stop}, x);
        substitute(l, {.start = start, .stop = stop}, stop, x);
        stop = start;
    }
}

struct Extension
{
    Tile<const Real> child;
    Rows map;
    Tile<Real> parent;
};

constexpr std::size_t kLong = 8;

bool follows(Rows map, std::size_t i) noexcept
{
    return map[i] == map[i - 1] + 1;
}

bool long_runs(Rows map) noexcept
{
    std::size_t runs = 1;
    for (std::size_t i = 1; i < map.size(); ++i)
    {
        runs += follows(map, i) ? 0U : 1U;
    }
    return runs * kLong <= map.size();
}

Index end_of(Rows map, Index from) noexcept
{
    std::size_t to = to_size(from) + 1;
    while (to < map.size() && follows(map, to))
    {
        ++to;
    }
    return to_index(to);
}

void add_entries(const Extension &extension, Index j, Index from, Index to) noexcept
{
    const Index s = extension.map[to_size(j)];
    for (Index i = from; i < to; ++i)
    {
        const Index r = extension.map[to_size(i)];
        extension.parent.at((std::max)(r, s), (std::min)(r, s)) += extension.child.at(i, j);
    }
}

void add_run(const Extension &extension, Index j, Index from, Index to) noexcept
{
    const Index s = extension.map[to_size(j)];
    const Index r = extension.map[to_size(from)];
    if (r < s)
    {
        add_entries(extension, j, from, to);
        return;
    }
    const std::size_t size = to_size(to - from);
    const std::span<const Real> x = extension.child.column(j).subspan(to_size(from), size);
    const std::span<Real> y = extension.parent.column(s).subspan(to_size(r), size);
    for (std::size_t i = 0; i < size; ++i)
    {
        y[i] += x[i];
    }
}

void add_runs(const Extension &extension) noexcept
{
    Index from = 0;
    while (from < extension.child.rows())
    {
        const Index to = end_of(extension.map, from);
        const Index columns = (std::min)(to, extension.child.columns());
        for (Index j = 0; j < columns; ++j)
        {
            add_run(extension, j, (std::max)(from, j), to);
        }
        from = to;
    }
}

}

Kernel::Capabilities Native::capabilities() const noexcept
{
    return {.invariant = true, .repeatable = true, .certified = true};
}

void Native::do_update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    subtract(*cells_, {.target = target, .l = l, .w = w, .lower = false});
}

void Native::do_schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    subtract(*cells_, {.target = target, .l = l, .w = w, .lower = true});
}

void Native::do_forward(Tile<const Real> l, Tile<Real> b)
{
    for (Index c = 0; c < b.columns(); ++c)
    {
        const std::span<Real> x = b.column(c);
        Index start = 0;
        for (; start + kFused <= l.columns(); start += kFused)
        {
            eliminate(l, {.start = start, .stop = start + kFused}, x);
            subtract_fused(l, start, x);
        }
        for (; start < l.columns(); ++start)
        {
            subtract_column(l, start, l.rows(), x);
        }
    }
}

void Native::do_backward(Tile<const Real> l, Tile<Real> b)
{
    for (Index c = 0; c < b.columns(); ++c)
    {
        if (l.columns() <= kTile)
        {
            substitute(l, {.start = 0, .stop = l.columns()}, l.rows(), b.column(c));
        }
        else
        {
            substitute_blocks(l, b.column(c));
        }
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
    const Extension extension{.child = child, .map = map, .parent = parent};
    if (long_runs(map))
    {
        add_runs(extension);
        return;
    }
    for (Index j = 0; j < child.columns(); ++j)
    {
        add_entries(extension, j, j, child.rows());
    }
}

void Native::do_absorb(const Absorption &absorption)
{
    biyos::linalg::absorb(*cells_, absorption);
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
