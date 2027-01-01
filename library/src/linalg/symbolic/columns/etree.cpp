#include "linalg/symbolic/columns/etree.hpp"

#include "core/numbers.hpp"
#include "linalg/symbolic/columns/adjacency.hpp"
#include "linalg/symbolic/forest.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

namespace
{

void climb(Index from, Index j, std::span<Index> ancestor, std::span<Index> parent) noexcept
{
    Index node = from;
    while (ancestor[to_size(node)] != kRoot && ancestor[to_size(node)] != j)
    {
        const Index next = ancestor[to_size(node)];
        ancestor[to_size(node)] = j;
        node = next;
    }
    if (ancestor[to_size(node)] == kRoot)
    {
        ancestor[to_size(node)] = j;
        parent[to_size(node)] = j;
    }
}

}

std::vector<Index> elimination_tree(const Adjacency &graph)
{
    std::vector<Index> parent(to_size(graph.size()), kRoot);
    std::vector<Index> ancestor(to_size(graph.size()), kRoot);
    for (Index j = 0; j < graph.size(); ++j)
    {
        for (const Index i : graph.neighbours(j))
        {
            if (i < j)
            {
                climb(i, j, ancestor, parent);
            }
        }
    }
    return parent;
}

}
