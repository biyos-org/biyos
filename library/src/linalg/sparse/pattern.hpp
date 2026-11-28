#pragma once

#include "core/numbers.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Pattern
{
  public:
    Pattern(Index size, std::vector<Offset> starts, std::vector<Index> rows);

    Index size() const noexcept;
    Offset entries() const noexcept;
    std::span<const Offset> starts() const noexcept;
    std::span<const Index> rows() const noexcept;
    std::span<const Index> column(Index j) const noexcept;

  private:
    Index size_;
    std::vector<Offset> starts_;
    std::vector<Index> rows_;
};

}
