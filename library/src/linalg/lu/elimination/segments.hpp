#pragma once

#include "core/numbers.hpp"

#include <algorithm>
#include <numeric>
#include <span>
#include <tuple>
#include <vector>

namespace biyos::linalg::lu
{

template <typename... T> class Segments
{
  public:
    void reset(Index count, Offset capacity)
    {
        (store<T>().resize(to_size(capacity)), ...);
        capacity_ = capacity;
        starts_.assign(to_size(count), 0);
        lengths_.assign(to_size(count), 0);
        rooms_.assign(to_size(count), 0);
        order_.resize(to_size(count));
        end_ = 0;
    }

    Offset capacity() const noexcept { return capacity_; }
    Index length(Index s) const noexcept { return lengths_[to_size(s)]; }

    template <typename U> std::span<U> at(Index s) noexcept
    {
        return std::span(store<U>()).subspan(first(s), size(s));
    }

    template <typename U> std::span<const U> at(Index s) const noexcept
    {
        return std::span(store<U>()).subspan(first(s), size(s));
    }

    void open(Index s, Index room) noexcept
    {
        starts_[to_size(s)] = end_;
        rooms_[to_size(s)] = room;
        end_ += room;
    }

    bool reserve(Index s, Index extra) noexcept
    {
        const Index need = length(s) + extra;
        if (need <= rooms_[to_size(s)])
        {
            return true;
        }
        if (end_ + need > capacity_)
        {
            compress();
        }
        if (end_ + need > capacity_)
        {
            return false;
        }
        const Offset doubled = (std::min)(2 * Offset{need}, to_offset(starts_.size()));
        const Index room = end_ + doubled > capacity_ ? need : to_index(to_size(doubled));
        move(starts_[to_size(s)], length(s), end_);
        open(s, room);
        return true;
    }

    void append(Index s, T... entry) noexcept
    {
        Index &length = lengths_[to_size(s)];
        const std::size_t k = to_size(starts_[to_size(s)] + length);
        ((store<T>()[k] = entry), ...);
        ++length;
    }

    void erase(Index s, Index k) noexcept
    {
        const std::size_t last = first(s) + size(s) - 1;
        const std::size_t at = first(s) + to_size(k);
        ((store<T>()[at] = store<T>()[last]), ...);
        --lengths_[to_size(s)];
    }

    void clear(Index s) noexcept
    {
        lengths_[to_size(s)] = 0;
        rooms_[to_size(s)] = 0;
    }

  private:
    template <typename U> std::vector<U> &store() noexcept
    {
        return std::get<std::vector<U>>(stores_);
    }

    template <typename U> const std::vector<U> &store() const noexcept
    {
        return std::get<std::vector<U>>(stores_);
    }

    std::size_t first(Index s) const noexcept { return to_size(starts_[to_size(s)]); }
    std::size_t size(Index s) const noexcept { return to_size(lengths_[to_size(s)]); }

    void move(Offset from, Index length, Offset to) noexcept
    {
        (std::copy_n(store<T>().begin() + from, length, store<T>().begin() + to), ...);
    }

    void compress() noexcept
    {
        std::iota(order_.begin(), order_.end(), 0);
        std::ranges::sort(order_, {}, [this](Index s) { return starts_[to_size(s)]; });
        Offset end = 0;
        for (const Index s : order_)
        {
            const std::size_t at = to_size(s);
            if (end != starts_[at])
            {
                move(starts_[at], lengths_[at], end);
            }
            starts_[at] = end;
            end += rooms_[at];
        }
        end_ = end;
    }

    std::tuple<std::vector<T>...> stores_;
    Offset capacity_ = 0;
    std::vector<Offset> starts_;
    std::vector<Index> lengths_;
    std::vector<Index> rooms_;
    std::vector<Index> order_;
    Offset end_ = 0;
};

}
