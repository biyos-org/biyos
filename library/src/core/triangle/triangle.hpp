#pragma once

#include "core/numbers.hpp"

#include <cstddef>
#include <numbers>

namespace biyos::triangle
{

inline constexpr Real kScale = std::numbers::sqrt2;

struct Cell
{
    Index row;
    Index column;

    bool operator==(const Cell &) const = default;
};

class Cells
{
  public:
    class Iterator
    {
      public:
        using value_type = Cell;
        using difference_type = std::ptrdiff_t;

        Iterator() = default;
        Iterator(Index order, Cell cell) noexcept;

        Cell operator*() const noexcept;
        Iterator &operator++() noexcept;
        Iterator operator++(int) noexcept;
        bool operator==(const Iterator &other) const noexcept;

      private:
        Index order_ = 0;
        Cell cell_{.row = 0, .column = 0};
    };

    explicit Cells(Index order) noexcept;

    Iterator begin() const noexcept;
    Iterator end() const noexcept;

  private:
    Index order_;
};

Offset n_cells(Index order) noexcept;
Index order_of(Offset cells) noexcept;
Offset slot_of(Index order, Cell cell) noexcept;
Cell cell_of(Index order, Offset slot) noexcept;
bool diagonal(Cell cell) noexcept;
Real scaled(Cell cell, Real value) noexcept;
Real unscaled(Cell cell, Real value) noexcept;

}
