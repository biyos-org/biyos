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
    Index front() const noexcept;
    void push(Index node, Index key);
    void move(Index node, Index key);
    void remove(Index node);
    Index pop();

  private:
    void sift(Index slot, Offset entry) noexcept;
    void put(Index slot, Offset entry) noexcept;
    void rise(Index slot, Offset entry) noexcept;
    void sink(Index slot, Offset entry) noexcept;

    std::vector<Offset> heap_;
    std::vector<Index> slot_;
    Index count_ = 0;
};

}
