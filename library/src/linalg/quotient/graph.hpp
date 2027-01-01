#pragma once

#include "core/numbers.hpp"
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
    std::span<Index> list(Index node) noexcept;
    std::span<const Index> list(Index node) const noexcept;
    Index adjacent(Index node) const noexcept;

    std::span<Index> open(Offset bound);
    void close(Index node, Index length) noexcept;
    void resize(Index node, Index adjacent, Index length) noexcept;

  private:
    void count(const Pattern &pattern, Index dense);
    void place();
    void link(const Pattern &pattern);
    void connect(Index i, Index j) noexcept;
    bool linked(Index i, Index j) const noexcept;
    void compact();
    Offset slide(Index node, Offset to) noexcept;
    Index keep(std::span<const Index> nodes, State wanted, Offset to) noexcept;

    std::vector<Index> cells_;
    std::vector<Offset> start_;
    std::vector<Index> length_;
    std::vector<Index> adjacent_;
    std::vector<State> state_;
    std::vector<Index> live_;
    Offset top_ = 0;
};

}
