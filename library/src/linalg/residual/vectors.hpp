#pragma once

#include "core/numbers.hpp"

#include <memory>
#include <span>

namespace biyos::linalg
{

class Vectors
{
  public:
    void reserve(Index rows, Index columns);
    Index columns() const noexcept;
    std::span<Real> column(Index j) noexcept;

  private:
    Index rows_ = 0;
    Index columns_ = 0;
    std::unique_ptr<Real[]> values_;
};

}
