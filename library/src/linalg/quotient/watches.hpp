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
    void add(Index element, Index node, Index spare) noexcept;
    void watch(Index element, Index node) noexcept;
    Index take(Index node) noexcept;
    Index after(Index element) const noexcept;
    Index spare(Index element) const noexcept;
    void move(Index from, Index into) noexcept;

  private:
    void link(Index element, Index node) noexcept;

    std::vector<Index> heads_;
    std::vector<Index> next_;
    std::vector<Index> watched_;
    std::vector<Index> spare_;
};

}
