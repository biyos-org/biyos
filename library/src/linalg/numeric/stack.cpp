#include "linalg/numeric/stack.hpp"

#include "core/env/error.hpp"
#include "core/memory/renew.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"

#include <algorithm>
#include <span>

namespace biyos::linalg::numeric
{

void Stack::reserve(Offset capacity)
{
    renew(values_, to_size(capacity));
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

Tile<Real> Stack::open(Shape shape)
{
    const Offset stop = top_ + area_of(shape);
    if (to_size(stop) > values_.size())
    {
        throw Error(ErrorKind::Internal, "contribution stack", "front is past the capacity");
    }
    const std::span<Real> front = std::span(values_).subspan(to_size(top_), to_size(stop - top_));
    std::ranges::fill(front, 0.0);
    peak_ = (std::max)(peak_, stop);
    return {front, shape, (std::max)(shape.rows, Index{1})};
}

Tile<const Real> Stack::block(Offset at, Shape shape) const
{
    const std::span<const Real> values(values_);
    return {values.subspan(to_size(at), to_size(area_of(shape))),
            shape,
            (std::max)(shape.rows, Index{1})};
}

void Stack::settle(Offset base, Tile<const Real> contribution)
{
    const Shape shape{.rows = contribution.rows(), .columns = contribution.columns()};
    Real *const start = values_.data() + base;
    for (Index j = 0; j < shape.columns; ++j)
    {
        const std::span<const Real> column = contribution.column(j).subspan(to_size(j));
        Real *const target = start + Offset{j} * shape.rows + j;
        if (target != column.data())
        {
            std::ranges::copy(column, target);
        }
    }
    top_ = base + area_of(shape);
}

bool Stack::take(const Stack &source)
{
    if (&source == this)
    {
        return true;
    }
    if (to_size(source.top_) > values_.size())
    {
        return false;
    }
    std::copy_n(source.values_.begin(), source.top_, values_.begin());
    top_ = source.top_;
    return true;
}

}
