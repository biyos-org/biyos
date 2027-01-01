#include "spy.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/product/absorb.hpp"

#include <algorithm>
#include <mutex>

namespace biyos::test
{

namespace
{

using linalg::Diagonal;
using linalg::Rows;
using linalg::Tile;

}

Spy::Spy(bool faulty) noexcept : armed_(faulty) {}

Spy::Spy(Interrupt &interrupt) noexcept : armed_(true), interrupt_(&interrupt) {}

Spy::Capabilities Spy::capabilities() const noexcept
{
    return {.invariant = true, .repeatable = true};
}

Index Spy::products() const
{
    const std::lock_guard lock(mutex_);
    return to_index(widths_.size()) + absorptions_;
}

Index Spy::absorptions() const
{
    const std::lock_guard lock(mutex_);
    return absorptions_;
}

Index Spy::widest() const
{
    const std::lock_guard lock(mutex_);
    return widths_.empty() ? 0 : (std::ranges::max)(widths_);
}

Index Spy::above(Index floor) const
{
    const std::lock_guard lock(mutex_);
    Index count = 0;
    for (const Index width : widths_)
    {
        count += width > floor ? 1 : 0;
    }
    return count;
}

void Spy::note(Index width)
{
    const std::lock_guard lock(mutex_);
    widths_.push_back(width);
}

void Spy::spring()
{
    if (!armed_.exchange(false))
    {
        return;
    }
    if (interrupt_ == nullptr)
    {
        throw Error(ErrorKind::Internal, "spy", "refused a product");
    }
    interrupt_->request();
}

void Spy::do_update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    native_.update(target, l, w);
}

void Spy::do_schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    note(target.columns());
    spring();
    native_.schur(target, l, w);
}

void Spy::do_forward(Tile<const Real> l, Tile<Real> b)
{
    native_.forward(l, b);
}

void Spy::do_backward(Tile<const Real> l, Tile<Real> b)
{
    native_.backward(l, b);
}

void Spy::do_divide_rows(Tile<Real> tile, const Diagonal &d)
{
    native_.divide_rows(tile, d);
}

void Spy::do_divide_columns(Tile<Real> tile, const Diagonal &d)
{
    native_.divide_columns(tile, d);
}

void Spy::do_extend_add(Tile<const Real> child, Rows map, Tile<Real> parent)
{
    native_.extend_add(child, map, parent);
}

void Spy::do_absorb(const linalg::Absorption &absorption)
{
    {
        const std::lock_guard lock(mutex_);
        ++absorptions_;
    }
    spring();
    Unchecked::absorb(native_, absorption);
}

void Spy::do_gather(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    native_.gather(from, rows, to);
}

void Spy::do_scatter(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    native_.scatter(from, rows, to);
}

void Spy::do_scatter_add(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    native_.scatter_add(from, rows, to);
}

}
