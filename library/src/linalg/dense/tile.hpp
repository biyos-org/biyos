#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/block.hpp"

#include <cstddef>
#include <span>
#include <type_traits>

namespace biyos::linalg
{

struct Shape
{
    Index rows;
    Index columns;
};

std::size_t length_of(std::size_t size, Shape shape, Index stride);
void check_part(Shape whole, Index row, Index column, Shape part);

template <typename T> class Tile
{
  public:
    Tile(std::span<T> values, Shape shape, Index stride)
        : values_(values.first(length_of(values.size(), shape, stride))), shape_(shape),
          stride_(stride)
    {
    }

    operator Tile<const T>() const noexcept
        requires(!std::is_const_v<T>)
    {
        return Tile<const T>(values_, shape_, stride_);
    }

    Index rows() const noexcept { return shape_.rows; }
    Index columns() const noexcept { return shape_.columns; }
    Index stride() const noexcept { return stride_; }
    T *data() const noexcept { return values_.data(); }

    T &at(Index i, Index j) const noexcept
    {
        return values_[to_size(i) + to_size(j) * to_size(stride_)];
    }

    std::span<T> column(Index j) const noexcept
    {
        if (shape_.rows == 0)
        {
            return {};
        }
        return values_.subspan(to_size(j) * to_size(stride_), to_size(shape_.rows));
    }

    Tile part(Index row, Index column, Shape shape) const
    {
        check_part(shape_, row, column, shape);
        const bool empty = shape.rows == 0 || shape.columns == 0;
        const std::size_t start = empty ? 0 : to_size(row) + to_size(column) * to_size(stride_);
        return Tile(values_.subspan(start), shape, stride_);
    }

  private:
    std::span<T> values_;
    Shape shape_;
    Index stride_;
};

Tile<Real> tile_of(Block &block);
Tile<const Real> tile_of(const Block &block);

}
