#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Matrix
{
  public:
    Matrix(Pattern pattern, std::vector<Real> values);

    const Pattern &pattern() const noexcept;
    std::span<const Real> values() const noexcept;

  private:
    Pattern pattern_;
    std::vector<Real> values_;
};

}
