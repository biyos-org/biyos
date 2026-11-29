#include "linalg/dense/tile.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/sparse/block.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>

namespace biyos::linalg
{

namespace
{

[[noreturn]] void refuse(const std::string &reason)
{
    throw Error(ErrorKind::InvalidArgument, "tile", reason);
}

std::string dimensions(Shape shape)
{
    return text_of(shape.rows) + " x " + text_of(shape.columns);
}

void check_shape(Shape shape)
{
    if (shape.rows < 0 || shape.columns < 0)
    {
        refuse("shape " + dimensions(shape) + " is negative");
    }
}

bool inside(Index start, Index count, Index whole)
{
    return start >= 0 && start <= whole && count <= whole - start;
}

template <typename T> Tile<T> tile_over(std::span<T> values, const Block &block)
{
    return {values, {block.rows(), block.columns()}, (std::max)(block.rows(), 1)};
}

}

std::size_t length_of(std::size_t size, Shape shape, Index stride)
{
    check_shape(shape);
    const Index least = (std::max)(shape.rows, 1);
    if (stride < least)
    {
        refuse("stride " + text_of(stride) + " is below " + text_of(least));
    }
    if (shape.rows == 0 || shape.columns == 0)
    {
        return 0;
    }
    const std::size_t length = to_size(shape.columns - 1) * to_size(stride) + to_size(shape.rows);
    if (length > size)
    {
        refuse(dimensions(shape) + " at stride " + text_of(stride) + " needs " + text_of(length) +
               " values, given " + text_of(size));
    }
    return length;
}

void check_part(Shape whole, Index row, Index column, Shape part)
{
    check_shape(part);
    if (!inside(row, part.rows, whole.rows) || !inside(column, part.columns, whole.columns))
    {
        refuse("part " + dimensions(part) + " at " + text_of(row) + ", " + text_of(column) +
               " is outside " + dimensions(whole));
    }
}

Tile<Real> tile_of(Block &block)
{
    return tile_over(block.values(), block);
}

Tile<const Real> tile_of(const Block &block)
{
    return tile_over(block.values(), block);
}

}
