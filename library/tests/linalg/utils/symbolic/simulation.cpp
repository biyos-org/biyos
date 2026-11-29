#include "symbolic/simulation.hpp"

#include "core/numbers.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/stack.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::test
{

namespace
{

using linalg::symbolic::block_of;
using linalg::symbolic::Children;
using linalg::symbolic::Sizes;

}

Offset simulated(const Children &children, std::span<const Sizes> sizes)
{
    Offset stack = 0;
    Offset peak = 0;
    std::vector<Index> path(children.roots().rbegin(), children.roots().rend());
    std::vector<bool> opened(sizes.size(), false);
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
        stack += block_of(sizes[k].front);
        peak = (std::max)(peak, stack);
        for (const Index c : children.of(node))
        {
            stack -= block_of(sizes[to_size(c)].contribution);
        }
        stack += block_of(sizes[k].contribution) - block_of(sizes[k].front);
    }
    return peak;
}

}
