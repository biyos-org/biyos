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

inline std::size_t height_of(std::span<const Cell> cells) noexcept
{
    return std::size_t{1} << (cells.size() - 1);
}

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
    for (std::size_t step = cells.size(); step > 0; --step)
    {
        const std::size_t height = std::size_t{1} << (step - 1);
        for (; rows >= height; rows -= height)
        {
            cells[step - 1](operands);
            operands = from_row(operands, height);
        }
    }
}

}
