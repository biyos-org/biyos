#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"

#include <vector>

namespace biyos::linalg::numeric
{

class Stack
{
  public:
    void reserve(Offset capacity);
    void clear() noexcept;

    static Offset size_of(Index order) noexcept;

    Offset top() const noexcept;
    Offset peak() const noexcept;
    Offset capacity() const noexcept;

    Tile<Real> open(Index order);
    Tile<const Real> block(Offset at, Index order) const;
    void settle(Offset base, Tile<const Real> contribution);
    void copy(const Stack &source);

  private:
    std::vector<Real> values_;
    Offset top_ = 0;
    Offset peak_ = 0;
};

}
