#include "symbolic/simulation.hpp"

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::test
{

namespace
{

using linalg::symbolic::Children;
using linalg::symbolic::Node;

}

std::vector<Areas> areas_of(std::span<const Node> nodes)
{
    std::vector<Areas> areas;
    for (const Node &node : nodes)
    {
        const Offset front = node.front;
        const Offset below = front - node.columns();
        areas.push_back({.front = node.pending ? front * node.columns() : front * front,
                         .block = node.pending ? 0 : below * below});
    }
    return areas;
}

Offset simulated(const Children &children, std::span<const Areas> areas)
{
    Offset stack = 0;
    Offset peak = 0;
    std::vector<Index> path(children.roots().rbegin(), children.roots().rend());
    std::vector<bool> opened(areas.size(), false);
    while (!path.empty())
    {
        const Index node = path.back();
        const std::size_t k = to_size(node);
        if (!opened[k])
        {
            opened[k] = true;
            const std::span<const Index> below = children.of(node);
            path.insert(path.end(), below.rbegin(), below.rend());
            continue;
        }
        path.pop_back();
        stack += areas[k].front;
        peak = (std::max)(peak, stack);
        for (const Index c : children.of(node))
        {
            stack -= areas[to_size(c)].block;
        }
        stack += areas[k].block - areas[k].front;
    }
    return peak;
}

}
