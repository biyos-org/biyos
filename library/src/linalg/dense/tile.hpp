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

inline Offset area_of(Shape shape) noexcept
{
    return Offset{shape.rows} * shape.columns;
}

std::size_t length_of(std::size_t size, Shape shape, Index stride);
[[noreturn]] void refuse_part(Shape whole, Index row, Index column, Shape part);

inline std::size_t extent_of(Shape shape, Index stride) noexcept
{
    if (shape.rows == 0 || shape.columns == 0)
    {
        return 0;
    }
    return to_size(shape.columns - 1) * to_size(stride) + to_size(shape.rows);
}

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
        return Tile<const T>(typename Tile<const T>::Valid{}, values_, shape_, stride_);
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
        if (!inside(row, shape.rows, shape_.rows) || !inside(column, shape.columns, shape_.columns))
        {
            refuse_part(shape_, row, column, shape);
        }
        const std::size_t extent = extent_of(shape, stride_);
        const std::size_t start =
            extent == 0 ? 0 : to_size(row) + to_size(column) * to_size(stride_);
        return Tile(Valid{}, values_.subspan(start, extent), shape, stride_);
    }

  private:
    template <typename> friend class Tile;

    struct Valid
    {
    };

    static bool inside(Index start, Index count, Index whole) noexcept
    {
        return start >= 0 && count >= 0 && start <= whole && count <= whole - start;
    }

    Tile(Valid, std::span<T> values, Shape shape, Index stride) noexcept
        : values_(values), shape_(shape), stride_(stride)
    {
    }

    std::span<T> values_;
    Shape shape_;
    Index stride_;
};

Tile<Real> tile_of(Block &block);
Tile<const Real> tile_of(const Block &block);

}
