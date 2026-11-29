#pragma once

#include "core/numbers.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Block
{
  public:
    Block(Index rows, Index columns);

    Index rows() const noexcept;
    Index columns() const noexcept;
    std::span<Real> values() noexcept;
    std::span<const Real> values() const noexcept;
    std::span<Real> column(Index j) noexcept;
    std::span<const Real> column(Index j) const noexcept;
    Real &at(Index i, Index j) noexcept;
    Real at(Index i, Index j) const noexcept;

  private:
    Index rows_;
    Index columns_;
    std::vector<Real> values_;
};

}
