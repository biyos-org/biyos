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

    struct Change
    {
        Tile<const Real> left;
        Tile<const Real> right;

        Real at(Index i, Index j) const noexcept
        {
            Real sum = 0.0;
            for (Index q = 0; q < left.columns(); ++q)
            {
                sum += left.at(i, q) * right.at(j, q);
            }
            return sum;
        }
    };

    struct Room
    {
        std::vector<Index> permutation;
        std::vector<Index> places;
        std::vector<Real> panel;
        Exchanges exchanges;

        void prepare(Index largest);
    };

    Window(Kernel &kernel, Tile<Real> front, Index summed, Room &room);

    Index first() const noexcept { return first_; }
    Index end() const noexcept { return end_; }
    Index current() const noexcept { return pending() == 0 ? summed() : end_; }

    Index column_at(Index place) const noexcept
    {
        return place < summed() ? permutation_[to_size(place)] : place;
    }

    Index place_of(Index column) const noexcept
    {
        return column < summed() ? places_[to_size(column)] : column;
    }

    Change change() const;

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
    std::span<Index> places_;
    Tile<Real> panel_;
    Exchanges &exchanges_;
    Index base_ = 0;
    Index last_ = 0;
    Index first_ = 0;
    Index end_ = 0;
};

}
