#pragma once

#include "core/numbers.hpp"
#include "tree/domain.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace biyos::tree
{

enum class State : std::uint8_t
{
    Open,
    Closed,
    Free,
};

struct Node
{
    std::uint64_t id;
    Real bound;
    Real proven;
    Real estimate;
    Index parent;
    Index depth;
    Index start;
    Index count;
    Index live;
    State state;
};

struct Child
{
    std::span<const Change> changes;
    Real bound;
    Real proven;
    Real estimate;
};

class Store
{
  public:
    explicit Store(Box box);

    Index root(Real bound, Real proven, Real estimate);
    std::span<const Index> add(Index parent, std::span<const Child> children);
    void close(Index slot);
    void move(Index slot);

    const Node &node(Index slot) const;
    std::span<const Change> changes(Index slot) const;
    const Box &box() const noexcept;
    Index current() const noexcept;

  private:
    static constexpr std::size_t kClasses = std::numeric_limits<Index>::digits + 1;

    struct Step
    {
        std::uint64_t id;
        Index count;
    };

    struct FreeList
    {
        Index first = -1;
        Index size = 0;

        Index take(Index next) noexcept;
        Index put(Index at) noexcept;
    };

    struct Spare
    {
        FreeList slots;
        std::array<FreeList, kClasses> ranges;
    };

    void check_open(Index slot) const;
    void stage(std::span<const Child> children);
    std::size_t fresh_changes(std::span<const Child> children) const;
    void reserve(std::span<const Child> children);
    Index insert(Index parent, const Child &child);
    Index take_slot();
    Index take_range(std::size_t length);
    void free_slot(Index slot);
    Index shared_depth(Index slot);
    void reserve_descent(Index slot);
    void climb(Index depth);
    void descend();

    Box box_;
    std::vector<Node> nodes_;
    std::vector<Change> arena_;
    Spare spare_;
    std::vector<Step> path_;
    std::vector<Index> chain_;
    std::vector<Change> staged_;
    std::vector<Index> added_;
    std::uint64_t next_id_ = 0;
    Index current_ = -1;
};

}
