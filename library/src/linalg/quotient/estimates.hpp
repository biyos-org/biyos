#pragma once

#include "core/numbers.hpp"
#include "linalg/quotient/graph.hpp"

#include <vector>

namespace biyos::linalg::quotient
{

struct Touch
{
    Index element = 0;
    Index pivots = 0;
    Offset beside = 0;
    Offset most = 0;
};

class Estimates
{
  public:
    void prepare(Index size);
    void start(Index node, Index degree) noexcept;
    void touch(Index node, const Touch &change) noexcept;
    void narrow(Index node, Offset least, Offset most) noexcept;
    void lower(Index node, Index weight) noexcept;
    void read(Index node) noexcept;
    void release(Index node) noexcept;

    Index least(Index node) const noexcept;
    Index most(Index node) const noexcept;
    Index key(Index node) const noexcept;
    Index pending(Index node) const noexcept;
    bool waits(Index node, Index element) const noexcept;
    bool ragged(Index node) const noexcept;
    bool covered(Index node) const noexcept;

  private:
    std::vector<Index> least_;
    std::vector<Index> most_;
    std::vector<Index> pending_;
    std::vector<bool> ragged_;
    std::vector<bool> covered_;
};

inline Index Estimates::least(Index node) const noexcept
{
    return least_[to_size(node)];
}

inline Index Estimates::most(Index node) const noexcept
{
    return most_[to_size(node)];
}

inline Index Estimates::key(Index node) const noexcept
{
    return pending(node) == kNone ? most(node) : least(node);
}

inline Index Estimates::pending(Index node) const noexcept
{
    return pending_[to_size(node)];
}

inline bool Estimates::waits(Index node, Index element) const noexcept
{
    return pending(node) == element;
}

inline bool Estimates::ragged(Index node) const noexcept
{
    return ragged_[to_size(node)];
}

inline bool Estimates::covered(Index node) const noexcept
{
    return covered_[to_size(node)];
}

}
