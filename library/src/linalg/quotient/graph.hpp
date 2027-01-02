#pragma once

#include "core/numbers.hpp"
#include "linalg/quotient/marks.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace biyos::linalg::quotient
{

inline constexpr Index kNone = -1;

enum class State : std::uint8_t
{
    Variable,
    Merged,
    Element,
    Absorbed,
    Dense,
};

class Graph
{
  public:
    void prepare(Index size, Offset entries);
    void load(const Pattern &pattern, Index dense);

    State state(Index node) const noexcept;
    void mark(Index node, State state) noexcept;
    void absorb(Index element, Index into) noexcept;
    std::span<Index> list(Index node) noexcept;
    std::span<const Index> list(Index node) const noexcept;
    Index adjacent(Index node) const noexcept;
    std::span<const Index> elements(Index node) const noexcept;

    std::span<Index> open(Offset bound);
    void close(Index node, Index length) noexcept;
    void resize(Index node, Index adjacent, Index length) noexcept;
    void tidy(Index node) noexcept;
    void trim(Index node, Index count) noexcept;

  private:
    void count(const Pattern &pattern, Index dense);
    void place();
    void link(const Pattern &pattern);
    void connect(Index i, Index j) noexcept;
    bool linked(Index i, Index j) const noexcept;
    void compact();
    Offset slide(Index node, Offset to) noexcept;
    Index owner_of(Index element) noexcept;

    std::vector<Index> cells_;
    std::vector<Offset> start_;
    std::vector<Index> length_;
    std::vector<Index> adjacent_;
    std::vector<State> state_;
    std::vector<Index> owner_;
    std::vector<Index> live_;
    std::vector<Index> elements_;
    Marks met_;
    Offset top_ = 0;
};

inline State Graph::state(Index node) const noexcept
{
    return state_[to_size(node)];
}

inline std::span<Index> Graph::list(Index node) noexcept
{
    return std::span(cells_).subspan(to_size(start_[to_size(node)]),
                                     to_size(length_[to_size(node)]));
}

inline std::span<const Index> Graph::list(Index node) const noexcept
{
    return std::span(cells_).subspan(to_size(start_[to_size(node)]),
                                     to_size(length_[to_size(node)]));
}

inline Index Graph::adjacent(Index node) const noexcept
{
    return adjacent_[to_size(node)];
}

inline std::span<const Index> Graph::elements(Index node) const noexcept
{
    return list(node).subspan(to_size(adjacent(node)));
}

}
