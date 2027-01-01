#pragma once

#include "core/numbers.hpp"

#include <vector>

namespace biyos::linalg::quotient
{

class Watches
{
  public:
    void prepare(Index size);
    void clear() noexcept;
    void watch(Index element, Index node) noexcept;
    Index take(Index node) noexcept;
    Index after(Index element) const noexcept;
    void move(Index from, Index into) noexcept;

  private:
    std::vector<Index> heads_;
    std::vector<Index> next_;
};

}
