#pragma once

#include "core/numbers.hpp"

#include <vector>

namespace biyos::linalg::quotient
{

class Queue
{
  public:
    void prepare(Index size);
    bool empty() const noexcept;
    void push(Index node, Index key);
    void remove(Index node);
    Index pop();

  private:
    bool before(Index a, Index b) const noexcept;
    void put(Index slot, Index node) noexcept;
    void rise(Index slot) noexcept;
    void sink(Index slot) noexcept;

    std::vector<Index> heap_;
    std::vector<Index> slot_;
    std::vector<Index> key_;
    Index count_ = 0;
};

}
