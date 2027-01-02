#include "linalg/kernel/tiled.hpp"

#include "core/env/fault.hpp"
#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/product/absorb.hpp"

#include <algorithm>
#include <cstddef>

namespace biyos::linalg
{

namespace
{

struct Strips
{
    Kernel &inner;
    Tile<Real> target;
    Tile<const Real> l;
    Tile<const Real> w;
    bool lower;
    Fault &fault;

    void operator()(std::size_t strip, std::size_t) const noexcept;
    void apply(Index first) const;
};

void Strips::operator()(std::size_t strip, std::size_t) const noexcept
{
    try
    {
        apply(to_index(strip) * kTile);
    }
    catch (...)
    {
        fault.keep(strip);
    }
}

void Strips::apply(Index first) const
{
    const Index width = (std::min)(kTile, target.columns() - first);
    const Tile<const Real> part = w.part(first, 0, {width, w.columns()});
    if (lower)
    {
        const Index rows = target.rows() - first;
        const Tile<const Real> below = l.part(first, 0, {rows, l.columns()});
        inner.schur(target.part(first, first, {rows, width}), below, part);
        return;
    }
    const Tile<Real> columns = target.part(0, first, {target.rows(), width});
    inner.update(columns, l, part);
}

Index tiles_of(Index columns) noexcept
{
    return (columns + kTile - 1) / kTile;
}

Index bands_of(const Absorption &absorption) noexcept
{
    const Index columns = absorption.target.columns();
    if (columns < kWide || absorption.sources.empty())
    {
        return 1;
    }
    Offset rows = 0;
    for (const Factored &source : absorption.sources)
    {
        rows += source.l.rows();
    }
    const Offset mean = rows / to_offset(absorption.sources.size());
    return static_cast<Index>(std::clamp(mean, Offset{1}, Offset{tiles_of(columns)}));
}

}

std::size_t lanes_of(Shape target) noexcept
{
    const Offset strips = tiles_of(target.columns);
    const Offset idle = kTile * strips * (strips - 1) / (2 * Offset{target.rows});
    return to_size(strips - idle);
}

Tiled::Tiled(Kernel &inner, Pool &pool, std::size_t threads, std::size_t lanes) noexcept
    : inner_(inner), pool_(pool), threads_(threads), lanes_(lanes)
{
}

Kernel::Capabilities Tiled::capabilities() const noexcept
{
    return inner_.capabilities();
}

std::size_t Tiled::widest() const noexcept
{
    return widest_;
}

void Tiled::do_update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    spread(target, l, w, false);
}

void Tiled::do_schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    spread(target, l, w, true);
}

void Tiled::do_forward(Tile<const Real> l, Tile<Real> b)
{
    Unchecked::forward(inner_, l, b);
}

void Tiled::do_backward(Tile<const Real> l, Tile<Real> b)
{
    Unchecked::backward(inner_, l, b);
}

void Tiled::do_divide_rows(Tile<Real> tile, const Diagonal &d)
{
    Unchecked::divide_rows(inner_, tile, d);
}

void Tiled::do_divide_columns(Tile<Real> tile, const Diagonal &d)
{
    Unchecked::divide_columns(inner_, tile, d);
}

void Tiled::do_extend_add(Tile<const Real> child, Rows map, Tile<Real> parent)
{
    Unchecked::extend_add(inner_, child, map, parent);
}

void Tiled::do_absorb(const Absorption &absorption)
{
    const Index count = bands_of(absorption);
    if (count == 1)
    {
        Unchecked::absorb(inner_, absorption);
        return;
    }
    widen(lanes_of({absorption.target.rows(), absorption.target.columns()}));
    Fault fault;
    Bands bands{.inner = inner_, .absorption = absorption, .count = count, .fault = fault};
    pool_.run(lanes_, to_size(count), bands);
    fault.raise();
}

void Tiled::do_gather(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    Unchecked::gather(inner_, from, rows, to);
}

void Tiled::do_scatter(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    Unchecked::scatter(inner_, from, rows, to);
}

void Tiled::do_scatter_add(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    Unchecked::scatter_add(inner_, from, rows, to);
}

void Tiled::Bands::operator()(std::size_t band, std::size_t) const noexcept
{
    try
    {
        apply(to_index(band));
    }
    catch (...)
    {
        fault.keep(band);
    }
}

void Tiled::Bands::apply(Index band) const
{
    const Offset columns = absorption.target.columns();
    Absorption part = absorption;
    part.first = static_cast<Index>(columns * band / count);
    part.last = static_cast<Index>(columns * (band + 1) / count);
    Unchecked::absorb(inner, part);
}

void Tiled::spread(Tile<Real> target, Tile<const Real> l, Tile<const Real> w, bool lower)
{
    if (target.columns() < kWide)
    {
        if (lower)
        {
            Unchecked::schur(inner_, target, l, w);
            return;
        }
        Unchecked::update(inner_, target, l, w);
        return;
    }
    const std::size_t count = to_size(tiles_of(target.columns()));
    widen(lower ? lanes_of({target.rows(), target.columns()}) : count);
    Fault fault;
    Strips strips{.inner = inner_,
                  .target = target,
                  .l = l,
                  .w = w,
                  .lower = lower,
                  .fault = fault};
    pool_.run(lanes_, count, strips);
    fault.raise();
}

void Tiled::widen(std::size_t needed) noexcept
{
    widest_ = (std::max)(widest_, needed);
    lanes_ = (std::min)(threads_, (std::max)(lanes_, widest_));
}

}
