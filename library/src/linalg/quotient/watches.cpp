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
}

void Watches::clear() noexcept
{
    std::ranges::fill(heads_, kNone);
}

void Watches::watch(Index element, Index node) noexcept
{
    next_[to_size(element)] = std::exchange(heads_[to_size(node)], element);
}

Index Watches::take(Index node) noexcept
{
    return std::exchange(heads_[to_size(node)], kNone);
}

Index Watches::after(Index element) const noexcept
{
    return next_[to_size(element)];
}

void Watches::move(Index from, Index into) noexcept
{
    Index element = take(from);
    while (element != kNone)
    {
        const Index next = after(element);
        watch(element, into);
        element = next;
    }
}

}
