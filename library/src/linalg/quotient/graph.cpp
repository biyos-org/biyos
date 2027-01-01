#include "linalg/quotient/graph.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>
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
    owner_.assign(to_size(size), 0);
    live_.assign(to_size(size), 0);
    elements_.assign(to_size(size), 0);
    met_.prepare(size);
    top_ = 0;
}

void Graph::load(const Pattern &pattern, Index dense)
{
    count(pattern, dense);
    place();
    link(pattern);
}

void Graph::mark(Index node, State state) noexcept
{
    state_[to_size(node)] = state;
}

void Graph::absorb(Index element, Index into) noexcept
{
    mark(element, State::Absorbed);
    owner_[to_size(element)] = into;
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

void Graph::tidy(Index node) noexcept
{
    const std::span<Index> cells = list(node);
    met_.renew();
    Index variables = 0;
    Index elements = 0;
    for (const Index entry : cells)
    {
        if (state(entry) == State::Variable)
        {
            cells[to_size(variables)] = entry;
            ++variables;
        }
        else if (const Index element = owner_of(entry);
                 state(element) == State::Element && !met_.has(element))
        {
            met_.set(element);
            elements_[to_size(elements)] = element;
            ++elements;
        }
    }
    std::ranges::copy(std::span(elements_).first(to_size(elements)),
                      cells.subspan(to_size(variables)).begin());
    resize(node, variables, variables + elements);
}

void Graph::trim(Index node, Index count) noexcept
{
    const std::span<Index> head = list(node).first(to_size(count));
    const auto merged = [this](Index entry) { return state(entry) == State::Merged; };
    const auto kept = std::remove_if(head.rbegin(), head.rend(), merged);
    const auto gone = static_cast<Index>(head.rend() - kept);
    start_[to_size(node)] += gone;
    resize(node, adjacent(node) - gone, length_[to_size(node)] - gone);
}

Index Graph::owner_of(Index element) noexcept
{
    Index owner = element;
    while (state(owner) == State::Absorbed)
    {
        owner = owner_[to_size(owner)];
    }
    while (state(element) == State::Absorbed)
    {
        element = std::exchange(owner_[to_size(element)], owner);
    }
    return owner;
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
    tidy(node);
    const std::span<const Index> kept = list(node);
    std::ranges::copy(kept, std::span(cells_).subspan(to_size(to)).begin());
    start_[to_size(node)] = to;
    return to + to_offset(kept.size());
}

}
