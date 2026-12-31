#pragma once

#include "core/numbers.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Turns
{
  public:
    static constexpr Index kNone = -1;

    void prepare(Index largest);
    void start(Index summed);
    void refuse(Index column, Index first);
    Index next(std::span<const Index> permutation, Index first, Index end);

  private:
    static constexpr Index kUntried = -1;

    Index untried(std::span<const Index> permutation, Index first);

    std::vector<Index> turns_;
    Index bound_ = 0;
};

}
