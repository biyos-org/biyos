#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/front/exchanges.hpp"
#include "linalg/kernel/kernel.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Window
{
  public:
    static constexpr Index kPending = 32;

    struct Room
    {
        std::vector<Index> permutation;
        std::vector<Real> panel;
        Exchanges exchanges;

        void prepare(Index largest);
    };

    Window(Kernel &kernel, Tile<Real> front, Index summed, Room &room);

    Index first() const noexcept { return first_; }
    Index end() const noexcept { return end_; }

    void open(Index count);
    Index bring(Index c);
    void exchange(Index i, Index j);
    void eliminate(const Diagonal &d);
    void skip();
    void flush();
    void close();

  private:
    Index pending() const noexcept { return first_ - base_; }
    Index summed() const noexcept { return to_index(permutation_.size()); }

    void check(Index c, Index limit) const
    {
        if (c < first_ || c >= limit)
        {
            refuse(c, limit);
        }
    }

    [[noreturn]] void refuse(Index c, Index limit) const;
    void swap(Index i, Index j);
    void refresh(Index c);
    void reserve(Index size);

    Kernel &kernel_;
    Tile<Real> front_;
    std::span<Index> permutation_;
    Tile<Real> panel_;
    Exchanges &exchanges_;
    Index base_ = 0;
    Index first_ = 0;
    Index end_ = 0;
};

}
