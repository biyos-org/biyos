#include "tiles/naive.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/product/absorb.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/vector/dot.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::test
{

namespace
{

using linalg::Block;
using linalg::Diagonal;
using linalg::dot;
using linalg::Factored;
using linalg::kTile;
using linalg::Rows;
using linalg::Tile;

void subtract_entry(Tile<Real> target, Tile<const Real> l, Tile<const Real> w, Index i, Index j)
{
    for (Index k = 0; k < l.columns(); ++k)
    {
        target.at(i, j) -= l.at(i, k) * w.at(j, k);
    }
}

struct Pair
{
    Real x;
    Real y;
};

Pair divided(const Diagonal &d, Index k, Pair value)
{
    const Real a = d.main[to_size(k)];
    const Real b = d.below[to_size(k)];
    const Real c = d.main[to_size(k + 1)];
    const Real determinant = a * c - b * b;
    return {(c * value.x - b * value.y) / determinant, (a * value.y - b * value.x) / determinant};
}

Real coupled(const Factored &source, Index i, Index j)
{
    const Tile<const Real> l = source.l;
    Real sum = 0.0;
    Index k = 0;
    for (const Index size : source.d.sizes)
    {
        for (Index p = k; p < k + size; ++p)
        {
            sum += l.at(i, p) * source.d.main[to_size(p)] * l.at(j, p);
        }
        if (size == 2)
        {
            const Real crossed = l.at(i, k) * l.at(j, k + 1) + l.at(i, k + 1) * l.at(j, k);
            sum += source.d.below[to_size(k)] * crossed;
        }
        k += size;
    }
    return sum;
}

Block unit_lower(Tile<const Real> packed, Index p)
{
    const Index n = packed.rows();
    Block l(n, n);
    for (Index j = 0; j < n; ++j)
    {
        l.at(j, j) = 1.0;
        for (Index i = j + 1; i < n && j < p; ++i)
        {
            l.at(i, j) = packed.at(i, j);
        }
    }
    return l;
}

Block middle(Tile<const Real> packed, const Diagonal &d)
{
    const Index n = packed.rows();
    const Index p = static_cast<Index>(d.main.size());
    Block m(n, n);
    Index k = 0;
    for (const Index size : d.sizes)
    {
        m.at(k, k) = d.main[to_size(k)];
        if (size == 2)
        {
            m.at(k + 1, k + 1) = d.main[to_size(k + 1)];
            m.at(k + 1, k) = d.below[to_size(k)];
            m.at(k, k + 1) = d.below[to_size(k)];
        }
        k += size;
    }
    for (Index i = p; i < n; ++i)
    {
        for (Index j = p; j < n; ++j)
        {
            m.at(i, j) = packed.at((std::max)(i, j), (std::min)(i, j));
        }
    }
    return m;
}

Block product(const Block &x, const Block &y)
{
    const Index n = x.rows();
    Block z(n, n);
    for (Index i = 0; i < n; ++i)
    {
        for (Index j = 0; j < n; ++j)
        {
            for (Index k = 0; k < n; ++k)
            {
                z.at(i, j) += x.at(i, k) * y.at(k, j);
            }
        }
    }
    return z;
}

Index block_end(Tile<const Real> l, Index j)
{
    const Index next = (j / kTile + 1) * kTile;
    return l.columns() <= kTile ? l.rows() : (std::min)(next, l.columns());
}

Real dot_between(std::span<const Real> x, std::span<const Real> y, Index start, Index stop)
{
    const std::size_t size = to_size(stop - start);
    return dot(x.subspan(to_size(start), size), y.subspan(to_size(start), size));
}

Block transposed(const Block &x)
{
    Block t(x.columns(), x.rows());
    for (Index j = 0; j < x.columns(); ++j)
    {
        for (Index i = 0; i < x.rows(); ++i)
        {
            t.at(j, i) = x.at(i, j);
        }
    }
    return t;
}

}

void naive_update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    for (Index i = 0; i < target.rows(); ++i)
    {
        for (Index j = 0; j < target.columns(); ++j)
        {
            subtract_entry(target, l, w, i, j);
        }
    }
}

void naive_schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    for (Index i = 0; i < target.rows(); ++i)
    {
        for (Index j = 0; j < target.columns() && j <= i; ++j)
        {
            subtract_entry(target, l, w, i, j);
        }
    }
}

void naive_forward(Tile<const Real> l, Tile<Real> b)
{
    for (Index c = 0; c < b.columns(); ++c)
    {
        for (Index i = 0; i < b.rows(); ++i)
        {
            for (Index j = 0; j < i && j < l.columns(); ++j)
            {
                b.at(i, c) -= l.at(i, j) * b.at(j, c);
            }
        }
    }
}

void naive_backward(Tile<const Real> l, Tile<Real> b)
{
    for (Index c = 0; c < b.columns(); ++c)
    {
        for (Index j = l.columns() - 1; j >= 0; --j)
        {
            const Index stop = block_end(l, j);
            b.at(j, c) -= dot_between(l.column(j), b.column(c), stop, l.rows());
            b.at(j, c) -= dot_between(l.column(j), b.column(c), j + 1, stop);
        }
    }
}

void naive_rows(Tile<Real> tile, const Diagonal &d)
{
    Index k = 0;
    for (const Index size : d.sizes)
    {
        for (Index i = 0; i < tile.rows(); ++i)
        {
            if (size == 1)
            {
                tile.at(i, k) = tile.at(i, k) / d.main[to_size(k)];
                continue;
            }
            const Pair pair = divided(d, k, {tile.at(i, k), tile.at(i, k + 1)});
            tile.at(i, k) = pair.x;
            tile.at(i, k + 1) = pair.y;
        }
        k += size;
    }
}

void naive_columns(Tile<Real> tile, const Diagonal &d)
{
    Index k = 0;
    for (const Index size : d.sizes)
    {
        for (Index c = 0; c < tile.columns(); ++c)
        {
            if (size == 1)
            {
                tile.at(k, c) = tile.at(k, c) / d.main[to_size(k)];
                continue;
            }
            const Pair pair = divided(d, k, {tile.at(k, c), tile.at(k + 1, c)});
            tile.at(k, c) = pair.x;
            tile.at(k + 1, c) = pair.y;
        }
        k += size;
    }
}

void naive_extend(Tile<const Real> child, Rows map, Tile<Real> parent)
{
    for (Index i = 0; i < child.rows(); ++i)
    {
        for (Index j = 0; j < child.columns() && j <= i; ++j)
        {
            const Index r = map[to_size(i)];
            const Index s = map[to_size(j)];
            if (r >= s)
            {
                parent.at(r, s) += child.at(i, j);
            }
            else
            {
                parent.at(s, r) += child.at(i, j);
            }
        }
    }
}

void naive_absorb(Tile<Real> target, const Factored &source, Rows places)
{
    for (Index i = 0; i < source.l.rows(); ++i)
    {
        for (Index j = 0; j <= i; ++j)
        {
            const Index r = places[to_size(source.rows[to_size(i)])];
            const Index s = places[to_size(source.rows[to_size(j)])];
            if (s < target.columns())
            {
                target.at(r, s) -= coupled(source, i, j);
            }
        }
    }
}

void naive_gather(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    for (Index i = 0; i < to.rows(); ++i)
    {
        for (Index c = 0; c < to.columns(); ++c)
        {
            to.at(i, c) = from.at(rows[to_size(i)], c);
        }
    }
}

void naive_scatter(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    for (Index i = 0; i < from.rows(); ++i)
    {
        for (Index c = 0; c < from.columns(); ++c)
        {
            to.at(rows[to_size(i)], c) = from.at(i, c);
        }
    }
}

void naive_scatter_add(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    for (Index i = 0; i < from.rows(); ++i)
    {
        for (Index c = 0; c < from.columns(); ++c)
        {
            to.at(rows[to_size(i)], c) += from.at(i, c);
        }
    }
}

void assemble(Tile<const Real> packed, const Diagonal &d, Tile<Real> a)
{
    const Block l = unit_lower(packed, static_cast<Index>(d.main.size()));
    const Block full = product(product(l, middle(packed, d)), transposed(l));
    for (Index j = 0; j < a.columns(); ++j)
    {
        for (Index i = 0; i < a.rows(); ++i)
        {
            a.at(i, j) = full.at(i, j);
        }
    }
}

}
