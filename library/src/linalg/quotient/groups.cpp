#include "linalg/quotient/groups.hpp"

#include "core/numbers.hpp"
#include "linalg/quotient/graph.hpp"

#include <algorithm>
#include <numeric>
#include <span>
#include <utility>

namespace biyos::linalg::quotient
{

void Groups::prepare(Index size)
{
    weight_.resize(to_size(size));
    next_.resize(to_size(size));
    last_.resize(to_size(size));
    clear();
}

void Groups::clear() noexcept
{
    std::ranges::fill(weight_, 1);
    std::ranges::fill(next_, kNone);
    std::iota(last_.begin(), last_.end(), Index{0});
}

void Groups::weigh(Index element, std::span<const Index> nodes) noexcept
{
    Index total = 0;
    for (const Index node : nodes)
    {
        total += weight(node);
    }
    weight_[to_size(element)] = total;
}

void Groups::join(Index into, Index from) noexcept
{
    weight_[to_size(into)] += std::exchange(weight_[to_size(from)], 0);
    next_[to_size(last_[to_size(into)])] = from;
    last_[to_size(into)] = last_[to_size(from)];
}

}
