#include "linalg/symbolic/flops.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/sources.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

namespace
{

Offset update_of(Offset rows, Offset columns) noexcept
{
    return columns * (2 * rows - columns + 1);
}

Offset eliminated_in(const Node &node, Index opened) noexcept
{
    Offset flops = 0;
    for (Index k = 1; k <= node.columns(); ++k)
    {
        const Offset below = node.front - k;
        flops = saturated_sum(flops, update_of(below, opened - k) + below);
    }
    return flops;
}

Offset applied_from(const Node &node, const Source &source) noexcept
{
    const Offset update = update_of(node.front - source.from, source.to - source.from);
    return saturated_product(node.columns(), update);
}

}

Offset flops_of(const Node &node) noexcept
{
    return eliminated_in(node, node.front);
}

Offset extra_of(Index columns, Index front, Index rows) noexcept
{
    const Offset zeros = Offset{rows} - front;
    const Offset mean = Offset{front} + rows - columns + 1;
    return saturated_product(saturated_product(zeros, columns), mean);
}

std::vector<Offset> flops_of(std::span<const Node> nodes, const Sources &sources)
{
    std::vector<Offset> flops;
    flops.reserve(nodes.size());
    for (std::size_t s = 0; s < nodes.size(); ++s)
    {
        Offset at = eliminated_in(nodes[s], nodes[s].opened().columns);
        for (const Source &source : sources.of(to_index(s)))
        {
            at = saturated_sum(at, applied_from(nodes[to_size(source.node)], source));
        }
        flops.push_back(at);
    }
    return flops;
}

}
