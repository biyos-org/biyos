#include "core/triangle/triangle.hpp"

#include "core/numbers.hpp"

#include <algorithm>
#include <ranges>

namespace biyos::triangle
{

namespace
{

Offset column_start(Index order, Offset column) noexcept
{
    return column * (2 * Offset{order} - column + 1) / 2;
}

}

Cells::Iterator::Iterator(Index order, Cell cell) noexcept : order_(order), cell_(cell) {}

Cell Cells::Iterator::operator*() const noexcept
{
    return cell_;
}

Cells::Iterator &Cells::Iterator::operator++() noexcept
{
    if (cell_.row + 1 < order_)
    {
        ++cell_.row;
        return *this;
    }
    ++cell_.column;
    cell_.row = cell_.column;
    return *this;
}

Cells::Iterator Cells::Iterator::operator++(int) noexcept
{
    const Iterator before = *this;
    ++*this;
    return before;
}

bool Cells::Iterator::operator==(const Iterator &other) const noexcept
{
    return cell_ == other.cell_;
}

Cells::Cells(Index order) noexcept : order_(order) {}

Cells::Iterator Cells::begin() const noexcept
{
    return Iterator(order_, Cell{.row = 0, .column = 0});
}

Cells::Iterator Cells::end() const noexcept
{
    return Iterator(order_, Cell{.row = order_, .column = order_});
}

Offset n_cells(Index order) noexcept
{
    return Offset{order} * (Offset{order} + 1) / 2;
}

Index order_of(Offset cells) noexcept
{
    Index order = 0;
    while (n_cells(order) < cells)
    {
        ++order;
    }
    return order;
}

Offset slot_of(Index order, Cell cell) noexcept
{
    return column_start(order, cell.column) + cell.row - cell.column;
}

Cell cell_of(Index order, Offset slot) noexcept
{
    const auto columns = std::views::iota(Index{0}, order);
    const auto start = [order](Index column) { return column_start(order, column); };
    const auto past = std::ranges::upper_bound(columns, slot, {}, start);
    const Offset column = (past - columns.begin()) - 1;
    return Cell{.row = static_cast<Index>(slot - column_start(order, column) + column),
                .column = static_cast<Index>(column)};
}

bool diagonal(Cell cell) noexcept
{
    return cell.row == cell.column;
}

Real scaled(Cell cell, Real value) noexcept
{
    return diagonal(cell) ? value : kScale * value;
}

Real unscaled(Cell cell, Real value) noexcept
{
    return diagonal(cell) ? value : value / kScale;
}

}
