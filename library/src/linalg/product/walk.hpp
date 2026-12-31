#pragma once

#include "core/numbers.hpp"
#include "linalg/product/cells.hpp"

#include <cstddef>
#include <span>

namespace biyos::linalg
{

struct Size
{
    std::size_t rows;
    std::size_t columns;
};

inline Operands from_row(Operands operands, std::size_t i) noexcept
{
    operands.target.data += i;
    operands.l.data += i;
    return operands;
}

inline Operands from_column(Operands operands, std::size_t j) noexcept
{
    operands.target.data += j * operands.target.stride;
    operands.w.data += j;
    return operands;
}

inline void descend(std::span<const Cell> cells, Operands operands, std::size_t rows) noexcept
{
    const std::size_t height = cells.size();
    for (; rows >= height; rows -= height)
    {
        cells.back()(operands);
        operands = from_row(operands, height);
    }
    if (rows > 0)
    {
        cells[rows - 1](operands);
    }
}

}
