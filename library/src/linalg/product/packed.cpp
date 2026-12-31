#include "linalg/product/packed.hpp"

#include "core/numbers.hpp"
#include "linalg/product/cells.hpp"
#include "linalg/product/walk.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace biyos::linalg
{

namespace
{

constexpr std::size_t kLine = 64;

void pack_w(const Operands &operands, std::size_t columns, Real *to) noexcept
{
    for (std::size_t j = 0; j < columns; j += 2)
    {
        const std::size_t width = (std::min)(std::size_t{2}, columns - j);
        for (std::size_t k = 0; k < operands.terms; ++k)
        {
            to = std::copy_n(operands.w.data + j + k * operands.w.stride, width, to);
        }
    }
}

void column(std::span<const Cell> cells,
            Operands operands,
            const Real *l,
            std::size_t rows) noexcept
{
    const std::size_t height = height_of(cells);
    const Strided<const Real> loose = operands.l;
    const std::size_t full = rows - rows % height;
    for (std::size_t i = 0; i < full; i += height)
    {
        operands.l = {.data = l + i * operands.terms, .stride = height};
        cells.back()(operands);
        operands.target.data += height;
    }
    operands.l = {.data = loose.data + full, .stride = loose.stride};
    descend(cells, operands, rows - full);
}

void block(const Cells &cells, const Operands &operands, const Real *w, Size size) noexcept
{
    alignas(kLine) Real l[kPackSide * kPackTerms];
    const std::size_t height = height_of(cells.two);
    for (std::size_t i = 0; i + height <= size.rows; i += height)
    {
        cells.pack(from_row(operands, i), l + i * operands.terms);
    }
    for (std::size_t j = 0; j < size.columns; j += 2)
    {
        const std::size_t width = (std::min)(std::size_t{2}, size.columns - j);
        Operands strip = from_column(operands, j);
        strip.w = {.data = w + j * operands.terms, .stride = width};
        column(width == 2 ? cells.two : cells.one, strip, l, size.rows);
    }
}

}

void subtract_packed(const Cells &cells, const Operands &operands, Size size) noexcept
{
    alignas(kLine) Real w[kPackSide * kPackTerms];
    for (std::size_t j = 0; j < size.columns; j += kPackSide)
    {
        const std::size_t columns = (std::min)(kPackSide, size.columns - j);
        const Operands strip = from_column(operands, j);
        pack_w(strip, columns, w);
        for (std::size_t i = 0; i < size.rows; i += kPackSide)
        {
            const std::size_t rows = (std::min)(kPackSide, size.rows - i);
            block(cells, from_row(strip, i), w, {.rows = rows, .columns = columns});
        }
    }
}

}
