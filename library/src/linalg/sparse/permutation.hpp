#pragma once

#include "core/numbers.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Permutation
{
  public:
    explicit Permutation(std::vector<Index> order);

    Index size() const noexcept;
    std::span<const Index> order() const noexcept;
    std::span<const Index> inverse() const noexcept;

  private:
    std::vector<Index> order_;
    std::vector<Index> inverse_;
};

}
