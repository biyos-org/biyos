#include "linalg/quotient/graph.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::linalg::quotient
{

namespace
{

Offset capacity_of(Index size, Offset entries)
{
    const Offset edges = entries - size;
    return 3 * edges + 2 * Offset{size};
}

}

void Graph::prepare(Index size, Offset entries)
{
    cells_.assign(to_size(capacity_of(size, entries)), 0);
    start_.assign(to_size(size), 0);
    length_.assign(to_size(size), 0);
    adjacent_.assign(to_size(size), 0);
    state_.assign(to_size(size), State::Variable);
    live_.assign(to_size(size), 0);
    top_ = 0;
}

void Graph::load(const Pattern &pattern, Index dense)
{
    count(pattern, dense);
    place();
    link(pattern);
}

State Graph::state(Index node) const noexcept
{
    return state_[to_size(node)];
}

void Graph::mark(Index node, State state) noexcept
{
    state_[to_size(node)] = state;
}

std::span<Index> Graph::list(Index node) noexcept
{
    return std::span(cells_).subspan(to_size(start_[to_size(node)]),
                                     to_size(length_[to_size(node)]));
}

std::span<const Index> Graph::list(Index node) const noexcept
{
    return std::span(cells_).subspan(to_size(start_[to_size(node)]),
                                     to_size(length_[to_size(node)]));
}

Index Graph::adjacent(Index node) const noexcept
{
    return adjacent_[to_size(node)];
}

std::span<Index> Graph::open(Offset bound)
{
    const Offset capacity = to_offset(cells_.size());
    if (top_ + bound > capacity)
    {
        compact();
    }
    if (top_ + bound > capacity)
    {
        throw Error(ErrorKind::Internal, "quotient graph", "ran out of room");
    }
    return std::span(cells_).subspan(to_size(top_), to_size(bound));
}

void Graph::close(Index node, Index length) noexcept
{
    start_[to_size(node)] = top_;
    resize(node, length, length);
    top_ += length;
}

void Graph::resize(Index node, Index adjacent, Index length) noexcept
{
    adjacent_[to_size(node)] = adjacent;
    length_[to_size(node)] = length;
}

void Graph::count(const Pattern &pattern, Index dense)
{
    std::ranges::fill(length_, 0);
    for (Index j = 0; j < pattern.size(); ++j)
    {
        for (const Index i : pattern.column(j))
        {
            if (i != j)
            {
                ++length_[to_size(i)];
                ++length_[to_size(j)];
            }
        }
    }
    for (Index i = 0; i < pattern.size(); ++i)
    {
        state_[to_size(i)] = length_[to_size(i)] > dense ? State::Dense : State::Variable;
    }
}

void Graph::place()
{
    top_ = 0;
    for (std::size_t i = 0; i < state_.size(); ++i)
    {
        start_[i] = top_;
        adjacent_[i] = 0;
        top_ += length_[i];
    }
}

void Graph::link(const Pattern &pattern)
{
    for (Index j = 0; j < pattern.size(); ++j)
    {
        for (const Index i : pattern.column(j))
        {
            if (linked(i, j))
            {
                connect(i, j);
                connect(j, i);
            }
        }
    }
    for (std::size_t i = 0; i < state_.size(); ++i)
    {
        length_[i] = adjacent_[i];
    }
}

void Graph::connect(Index i, Index j) noexcept
{
    Index &filled = adjacent_[to_size(i)];
    cells_[to_size(start_[to_size(i)] + filled)] = j;
    ++filled;
}

bool Graph::linked(Index i, Index j) const noexcept
{
    return i != j && state(i) == State::Variable && state(j) == State::Variable;
}

void Graph::compact()
{
    std::size_t live = 0;
    for (std::size_t i = 0; i < state_.size(); ++i)
    {
        if (state_[i] == State::Variable || state_[i] == State::Element)
        {
            live_[live] = to_index(i);
            ++live;
        }
    }
    const std::span<Index> nodes = std::span(live_).first(live);
    std::ranges::sort(nodes, {}, [this](Index node) { return start_[to_size(node)]; });
    Offset to = 0;
    for (const Index node : nodes)
    {
        to = slide(node, to);
    }
    top_ = to;
}

Offset Graph::slide(Index node, Offset to) noexcept
{
    const std::span<const Index> old = list(node);
    const auto split = to_size(adjacent_[to_size(node)]);
    const Index adjacent = keep(old.first(split), State::Variable, to);
    const Index elements = keep(old.subspan(split), State::Element, to + adjacent);
    start_[to_size(node)] = to;
    resize(node, adjacent, adjacent + elements);
    return to + adjacent + elements;
}

Index Graph::keep(std::span<const Index> nodes, State wanted, Offset to) noexcept
{
    Index kept = 0;
    for (const Index node : nodes)
    {
        if (state(node) == wanted)
        {
            cells_[to_size(to + kept)] = node;
            ++kept;
        }
    }
    return kept;
}

}
