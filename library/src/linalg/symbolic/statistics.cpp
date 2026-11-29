#include "linalg/symbolic/statistics.hpp"

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

namespace
{

Offset entries_of(std::span<const Index> counts) noexcept
{
    Offset entries = 0;
    for (const Index count : counts)
    {
        entries += count;
    }
    return entries;
}

Offset stored_of(const Node &node) noexcept
{
    const Offset k = node.columns();
    return k * node.front - k * (k - 1) / 2;
}

Offset flops_of(const Node &node) noexcept
{
    Offset flops = 0;
    for (Index i = 0; i < node.columns(); ++i)
    {
        const Offset below = node.front - 1 - i;
        flops = saturated_sum(flops, below * (below + 2));
    }
    return flops;
}

Index depth_of(std::span<const Node> nodes)
{
    std::vector<Index> depths(nodes.size());
    Index depth = 0;
    for (std::size_t s = nodes.size(); s-- > 0;)
    {
        const Index p = nodes[s].parent;
        depths[s] = p == kRoot ? 1 : depths[to_size(p)] + 1;
        depth = (std::max)(depth, depths[s]);
    }
    return depth;
}

template <typename T> T share_of(T value, Real ratio) noexcept
{
    const Real room = std::ceil(ratio * static_cast<Real>(value));
    const Real limit = static_cast<Real>((std::numeric_limits<T>::max)());
    return room < limit ? static_cast<T>(room) : (std::numeric_limits<T>::max)();
}

}

Statistics statistics_of(std::span<const Node> nodes, std::span<const Index> counts, Offset stack)
{
    Statistics statistics{.entries = entries_of(counts),
                          .stored = 0,
                          .flops = 0,
                          .supernodes = to_index(nodes.size()),
                          .front = 0,
                          .depth = depth_of(nodes),
                          .stack = stack};
    for (const Node &node : nodes)
    {
        statistics.stored = saturated_sum(statistics.stored, stored_of(node));
        statistics.flops = saturated_sum(statistics.flops, flops_of(node));
        statistics.front = (std::max)(statistics.front, node.front);
    }
    return statistics;
}

Slack slack_of(const Statistics &statistics, Real ratio)
{
    return {.stored = share_of(statistics.stored, ratio),
            .stack = share_of(statistics.stack, ratio),
            .front = share_of(statistics.front, ratio)};
}

}
