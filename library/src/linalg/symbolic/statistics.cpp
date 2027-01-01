#include "linalg/symbolic/statistics.hpp"

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/flops.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <algorithm>
#include <cstddef>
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

}

Work work_of(std::span<const Node> nodes) noexcept
{
    Work work;
    for (const Node &node : nodes)
    {
        work.stored = saturated_sum(work.stored, stored_of(node));
        work.flops = saturated_sum(work.flops, flops_of(node));
    }
    return work;
}

Statistics statistics_of(std::span<const Node> nodes,
                         std::span<const Index> counts,
                         Offset stack,
                         Index depth) noexcept
{
    const Work work = work_of(nodes);
    Statistics statistics{.entries = entries_of(counts),
                          .stored = work.stored,
                          .flops = work.flops,
                          .supernodes = to_index(nodes.size()),
                          .front = 0,
                          .depth = depth,
                          .stack = stack};
    for (const Node &node : nodes)
    {
        statistics.front = (std::max)(statistics.front, node.front);
    }
    return statistics;
}

Statistics statistics_of(std::span<const Node> nodes, std::span<const Index> counts, Offset stack)
{
    return statistics_of(nodes, counts, stack, depth_of(nodes));
}

}
