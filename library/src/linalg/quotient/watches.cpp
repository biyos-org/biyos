#include "linalg/quotient/watches.hpp"

#include "core/numbers.hpp"
#include "linalg/quotient/graph.hpp"

#include <algorithm>
#include <utility>

namespace biyos::linalg::quotient
{

void Watches::prepare(Index size)
{
    heads_.assign(to_size(size), kNone);
    next_.assign(to_size(size), kNone);
    watched_.assign(to_size(size), kNone);
    spare_.assign(to_size(size), kNone);
}

void Watches::clear() noexcept
{
    std::ranges::fill(heads_, kNone);
}

void Watches::add(Index element, Index node, Index spare) noexcept
{
    spare_[to_size(element)] = spare;
    link(element, node);
}

void Watches::watch(Index element, Index node) noexcept
{
    spare_[to_size(element)] = watched_[to_size(element)];
    link(element, node);
}

Index Watches::take(Index node) noexcept
{
    return std::exchange(heads_[to_size(node)], kNone);
}

Index Watches::after(Index element) const noexcept
{
    return next_[to_size(element)];
}

Index Watches::spare(Index element) const noexcept
{
    return spare_[to_size(element)];
}

void Watches::move(Index from, Index into) noexcept
{
    Index element = take(from);
    while (element != kNone)
    {
        const Index next = after(element);
        link(element, into);
        element = next;
    }
}

void Watches::link(Index element, Index node) noexcept
{
    watched_[to_size(element)] = node;
    next_[to_size(element)] = std::exchange(heads_[to_size(node)], element);
}

}
