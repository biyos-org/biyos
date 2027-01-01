#include "linalg/symbolic/stack.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/symbolic/assembly.hpp"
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

struct Load
{
    Offset peak;
    Offset block;

    Offset key() const noexcept { return peak - block; }
};

struct Descending
{
    std::span<const Load> loads;

    bool operator()(Index a, Index b) const noexcept
    {
        return loads[to_size(a)].key() > loads[to_size(b)].key();
    }
};

Offset peak_of(std::span<const Index> children, std::span<const Load> loads, Offset front)
{
    Offset held = 0;
    Offset peak = 0;
    for (const Index c : children)
    {
        peak = (std::max)(peak, saturated_sum(held, loads[to_size(c)].peak));
        held = saturated_sum(held, loads[to_size(c)].block);
    }
    return (std::max)(peak, saturated_sum(held, front));
}

}

Offset block_of(Index order) noexcept
{
    return Offset{order} * Offset{order};
}

void arrange(Children &children, std::span<const Sizes> sizes)
{
    std::vector<Load> loads(sizes.size());
    const Descending descending{.loads = loads};
    for (Index node = 0; node < children.size(); ++node)
    {
        const std::size_t k = to_size(node);
        std::ranges::stable_sort(children.of(node), descending);
        loads[k] = {.peak = peak_of(children.of(node), loads, block_of(sizes[k].front)),
                    .block = block_of(sizes[k].contribution)};
    }
}

Offset stack_of(std::span<const Node> nodes)
{
    std::vector<Offset> bases(nodes.size(), kLargestOffset);
    Offset top = 0;
    Offset peak = 0;
    for (std::size_t s = 0; s < nodes.size(); ++s)
    {
        const Offset base = (std::min)(bases[s], top);
        const Index parent = nodes[s].parent;
        if (parent != kRoot)
        {
            bases[to_size(parent)] = (std::min)(bases[to_size(parent)], base);
        }
        peak = (std::max)(peak, saturated_sum(top, area_of(nodes[s].opened())));
        top = saturated_sum(base, area_of(nodes[s].block()));
    }
    return peak;
}

}
