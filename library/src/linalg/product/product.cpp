#include "linalg/product/product.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/product/cells.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace biyos::linalg
{

namespace
{

constexpr std::size_t kTerms = 32;

struct Size
{
    std::size_t rows;
    std::size_t columns;
    std::size_t terms;
};

Size size_of(const Product &product) noexcept
{
    return {.rows = to_size(product.target.rows()),
            .columns = to_size(product.target.columns()),
            .terms = to_size(product.l.columns())};
}

template <typename T> Strided<T> strided(Tile<T> tile) noexcept
{
    return {.data = tile.data(), .stride = to_size(tile.stride())};
}

Operands operands_of(const Product &product) noexcept
{
    return {.target = strided(product.target),
            .l = strided(product.l),
            .w = strided(product.w),
            .terms = to_size(product.l.columns())};
}

Operands from_column(Operands operands, std::size_t j) noexcept
{
    operands.target.data += j * operands.target.stride;
    operands.w.data += j;
    return operands;
}

Operands from_row(Operands operands, std::size_t i) noexcept
{
    operands.target.data += i;
    operands.l.data += i;
    return operands;
}

Operands from_term(Operands operands, std::size_t k, std::size_t size) noexcept
{
    operands.l.data += k * operands.l.stride;
    operands.w.data += k * operands.w.stride;
    operands.terms = size;
    return operands;
}

void descend(std::span<const Cell> cells, Operands operands, std::size_t rows) noexcept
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

void pass(const Cells &cells, const Operands &operands, Size size, bool lower) noexcept
{
    const Pass run = cells.passes[size.terms - 1];
    for (std::size_t j = 0; j < size.columns; ++j)
    {
        const std::size_t first = lower ? j : 0;
        run(from_row(from_column(operands, j), first), size.rows - first);
    }
}

void strip(const Cells &cells, const Operands &operands, Size size, bool lower) noexcept
{
    const std::size_t pairs = size.columns - size.columns % 2;
    for (std::size_t j = 0; j < pairs; j += 2)
    {
        const Operands pair = from_column(operands, j);
        if (lower)
        {
            cells.one[0](from_row(pair, j));
        }
        const std::size_t first = lower ? j + 1 : 0;
        descend(cells.two, from_row(pair, first), size.rows - first);
    }
    if (pairs < size.columns)
    {
        const std::size_t first = lower ? pairs : 0;
        descend(cells.one, from_row(from_column(operands, pairs), first), size.rows - first);
    }
}

}

void subtract(const Cells &cells, const Product &product) noexcept
{
    const Size size = size_of(product);
    if (size.rows == 0 || size.columns == 0 || size.terms == 0)
    {
        return;
    }
    const Operands operands = operands_of(product);
    if (size.terms <= cells.passes.size())
    {
        pass(cells, operands, size, product.lower);
        return;
    }
    for (std::size_t k = 0; k < size.terms; k += kTerms)
    {
        const std::size_t taken = (std::min)(kTerms, size.terms - k);
        strip(cells, from_term(operands, k, taken), size, product.lower);
    }
}

}
