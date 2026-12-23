#pragma once

#include "core/numbers.hpp"

#include <vector>

namespace biyos::linalg::lu
{

class Buckets
{
  public:
    void reset(Index items);
    void place(Index item, Index count) noexcept;
    void drop(Index item) noexcept;
    Index head(Index count) const noexcept;
    Index next(Index item) const noexcept;

  private:
    std::vector<Index> heads_;
    std::vector<Index> next_;
    std::vector<Index> previous_;
    std::vector<Index> counts_;
};

struct Lists
{
    Buckets columns;
    Buckets rows;
};

}
