#include "linalg/symbolic/assembly.hpp"

#include "core/numbers.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/stack.hpp"
#include "linalg/symbolic/supernodes.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

namespace
{

struct Groups
{
    std::span<const Index> starts;
    std::vector<Index> of;
    std::vector<Index> columns;
    std::vector<Sizes> sizes;
    std::vector<Index> parent;
};

bool owns(std::span<const Index> owner, std::size_t s) noexcept
{
    return owner[s] == to_index(s);
}

std::size_t count_groups(std::span<const Index> owner) noexcept
{
    std::size_t count = 0;
    for (std::size_t s = 0; s < owner.size(); ++s)
    {
        if (owns(owner, s))
        {
            ++count;
        }
    }
    return count;
}

std::vector<Index> groups_of(std::span<const Index> owner)
{
    std::vector<Index> ids(owner.size());
    Index count = 0;
    for (std::size_t s = 0; s < owner.size(); ++s)
    {
        if (owns(owner, s))
        {
            ids[s] = count++;
        }
    }
    std::vector<Index> of(owner.size());
    for (std::size_t s = 0; s < owner.size(); ++s)
    {
        of[s] = ids[to_size(owner[s])];
    }
    return of;
}

Groups grouped(const Supernodes &supernodes, std::span<const Index> owner)
{
    const std::size_t size = count_groups(owner);
    Groups groups{.starts = supernodes.starts,
                  .of = groups_of(owner),
                  .columns = std::vector<Index>(size, 0),
                  .sizes = std::vector<Sizes>(size),
                  .parent = std::vector<Index>(size)};
    for (Index s = 0; s < supernodes.size(); ++s)
    {
        groups.columns[to_size(groups.of[to_size(s)])] += supernodes.columns(s);
    }
    for (Index s = 0; s < supernodes.size(); ++s)
    {
        if (!owns(owner, to_size(s)))
        {
            continue;
        }
        const std::size_t g = to_size(groups.of[to_size(s)]);
        const Index below = supernodes.fronts[to_size(s)] - supernodes.columns(s);
        const Index p = supernodes.parent[to_size(s)];
        groups.sizes[g] = {.front = groups.columns[g] + below, .contribution = below};
        groups.parent[g] = p == kRoot ? kRoot : groups.of[to_size(p)];
    }
    return groups;
}

std::vector<Node> nodes_of(const Groups &groups, const Permutation &order)
{
    std::vector<Node> nodes(to_size(order.size()));
    Index start = 0;
    for (std::size_t k = 0; k < nodes.size(); ++k)
    {
        const std::size_t g = to_size(order.order()[k]);
        const Index p = groups.parent[g];
        const Index stop = start + groups.columns[g];
        nodes[k] = {.start = start,
                    .stop = stop,
                    .front = groups.sizes[g].front,
                    .parent = p == kRoot ? kRoot : order.inverse()[to_size(p)]};
        start = stop;
    }
    return nodes;
}

std::vector<Index> order_of(const Groups &groups, const Permutation &order)
{
    std::vector<Index> next(groups.columns.size());
    Index start = 0;
    for (const Index g : order.order())
    {
        next[to_size(g)] = start;
        start += groups.columns[to_size(g)];
    }
    std::vector<Index> columns(to_size(start));
    for (std::size_t s = 0; s + 1 < groups.starts.size(); ++s)
    {
        Index &at = next[to_size(groups.of[s])];
        for (Index j = groups.starts[s]; j < groups.starts[s + 1]; ++j)
        {
            columns[to_size(at++)] = j;
        }
    }
    return columns;
}

}

std::vector<Index> parents_of(std::span<const Node> nodes)
{
    std::vector<Index> parent(nodes.size());
    for (std::size_t node = 0; node < nodes.size(); ++node)
    {
        parent[node] = nodes[node].parent;
    }
    return parent;
}

Assembly assembly_of(const Supernodes &supernodes, std::span<const Index> owner)
{
    const Groups groups = grouped(supernodes, owner);
    Children children(groups.parent);
    const Offset stack = arrange(children, groups.sizes);
    const Permutation order(postorder(children));
    return {.nodes = nodes_of(groups, order), .order = order_of(groups, order), .stack = stack};
}

}
