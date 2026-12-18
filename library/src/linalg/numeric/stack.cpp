#include "linalg/numeric/stack.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"

#include <algorithm>
#include <span>

namespace biyos::linalg::numeric
{

Offset Stack::size_of(Index order) noexcept
{
    return Offset{order} * order;
}

void Stack::reserve(Offset capacity)
{
    values_.assign(to_size(capacity), 0.0);
    clear();
}

void Stack::clear() noexcept
{
    top_ = 0;
    peak_ = 0;
}

Offset Stack::top() const noexcept
{
    return top_;
}

Offset Stack::peak() const noexcept
{
    return peak_;
}

Offset Stack::capacity() const noexcept
{
    return to_offset(values_.size());
}

Tile<Real> Stack::open(Index order)
{
    const Offset stop = top_ + size_of(order);
    if (to_size(stop) > values_.size())
    {
        throw Error(ErrorKind::Internal, "contribution stack", "front is past the capacity");
    }
    const std::span<Real> front = std::span(values_).subspan(to_size(top_), to_size(stop - top_));
    std::ranges::fill(front, 0.0);
    peak_ = (std::max)(peak_, stop);
    return {front, {order, order}, (std::max)(order, Index{1})};
}

Tile<const Real> Stack::block(Offset at, Index order) const
{
    const std::span<const Real> values(values_);
    return {values.subspan(to_size(at), to_size(size_of(order))),
            {order, order},
            (std::max)(order, Index{1})};
}

void Stack::settle(Offset base, Tile<const Real> contribution)
{
    const Index order = contribution.rows();
    Real *const start = values_.data() + base;
    for (Index j = 0; j < order; ++j)
    {
        const std::span<const Real> column = contribution.column(j).subspan(to_size(j));
        Real *const target = start + Offset{j} * order + j;
        if (target != column.data())
        {
            std::ranges::copy(column, target);
        }
    }
    top_ = base + size_of(order);
}

void Stack::take(const Stack &source)
{
    if (to_size(source.top_) > values_.size())
    {
        throw Error(ErrorKind::Internal, "contribution stack", "held part is past the capacity");
    }
    std::copy_n(source.values_.begin(), source.top_, values_.begin());
    top_ = source.top_;
    peak_ = top_;
}

}
