#include "linalg/product/product.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/product/cells.hpp"
#include "linalg/product/packed.hpp"
#include "linalg/product/walk.hpp"

#include <algorithm>
#include <cstddef>

namespace biyos::linalg
{

namespace
{

constexpr std::size_t kNear = 4096;
constexpr std::size_t kFew = 16;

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

Operands from_term(Operands operands, std::size_t k, std::size_t size) noexcept
{
    operands.l.data += k * operands.l.stride;
    operands.w.data += k * operands.w.stride;
    operands.terms = size;
    return operands;
}

void pass(const Cells &cells, const Operands &operands, Size size, bool lower) noexcept
{
    const Pass run = cells.passes[operands.terms - 1];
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
            cells.one.front()(from_row(pair, j));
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

void stairs(const Cells &cells, const Operands &operands, Size size) noexcept
{
    for (std::size_t j = 0; j < size.columns; j += kPackSide)
    {
        const std::size_t width = (std::min)(kPackSide, size.columns - j);
        const Operands corner = from_row(from_column(operands, j), j);
        strip(cells, corner, {.rows = width, .columns = width}, true);
        const Size below = {.rows = size.rows - j - width, .columns = width};
        subtract_packed(cells, from_row(corner, width), below);
    }
}

void group(const Cells &cells, const Operands &operands, Size size, bool lower) noexcept
{
    if (size.columns < kFew || size.rows * operands.terms <= kNear)
    {
        strip(cells, operands, size, lower);
    }
    else if (lower)
    {
        stairs(cells, operands, size);
    }
    else
    {
        subtract_packed(cells, operands, size);
    }
}

}

void subtract(const Cells &cells, const Product &product) noexcept
{
    const Operands operands = operands_of(product);
    const Size size = {.rows = to_size(product.target.rows()),
                       .columns = to_size(product.target.columns())};
    if (size.rows == 0 || size.columns == 0 || operands.terms == 0)
    {
        return;
    }
    if (operands.terms <= cells.passes.size())
    {
        pass(cells, operands, size, product.lower);
        return;
    }
    for (std::size_t k = 0; k < operands.terms; k += kPackTerms)
    {
        const std::size_t taken = (std::min)(kPackTerms, operands.terms - k);
        group(cells, from_term(operands, k, taken), size, product.lower);
    }
}

}
