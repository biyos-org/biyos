#pragma once

#include "core/numbers.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::quotient
{

class Groups
{
  public:
    void prepare(Index size);
    void clear() noexcept;
    void weigh(Index element, std::span<const Index> nodes) noexcept;
    void join(Index into, Index from) noexcept;

    Index weight(Index node) const noexcept;
    Index after(Index node) const noexcept;

  private:
    std::vector<Index> weight_;
    std::vector<Index> next_;
    std::vector<Index> last_;
};

inline Index Groups::weight(Index node) const noexcept
{
    return weight_[to_size(node)];
}

inline Index Groups::after(Index node) const noexcept
{
    return next_[to_size(node)];
}

}
