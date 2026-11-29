#include "linalg/symbolic/supernodes.hpp"

#include "core/numbers.hpp"
#include "linalg/symbolic/forest.hpp"

#include <cstddef>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

namespace biyos::linalg::symbolic
{

namespace
{

std::vector<Index> child_counts(std::span<const Index> parent)
{
    std::vector<Index> children(parent.size(), 0);
    for (const Index p : parent)
    {
        if (p != kRoot)
        {
            ++children[to_size(p)];
        }
    }
    return children;
}

std::vector<Index> starts_of(std::span<const Index> parent, std::span<const Index> counts)
{
    const std::vector<Index> children = child_counts(parent);
    std::vector<Index> starts;
    starts.reserve(parent.size() + 1);
    starts.push_back(0);
    for (std::size_t j = 1; j < parent.size(); ++j)
    {
        const bool chain = parent[j - 1] == to_index(j) && children[j] == 1;
        if (!chain || counts[j] != counts[j - 1] - 1)
        {
            starts.push_back(to_index(j));
        }
    }
    if (!parent.empty())
    {
        starts.push_back(to_index(parent.size()));
    }
    return starts;
}

std::vector<Index> parents_of(std::span<const Index> starts, std::span<const Index> parent)
{
    const std::size_t size = starts.size() - 1;
    std::vector<Index> owner(parent.size());
    for (std::size_t s = 0; s < size; ++s)
    {
        for (Index j = starts[s]; j < starts[s + 1]; ++j)
        {
            owner[to_size(j)] = to_index(s);
        }
    }
    std::vector<Index> parents(size);
    for (std::size_t s = 0; s < size; ++s)
    {
        const Index p = parent[to_size(starts[s + 1] - 1)];
        parents[s] = p == kRoot ? kRoot : owner[to_size(p)];
    }
    return parents;
}

std::vector<Index> fronts_of(std::span<const Index> starts, std::span<const Index> counts)
{
    std::vector<Index> fronts(starts.size() - 1);
    for (std::size_t s = 0; s < fronts.size(); ++s)
    {
        fronts[s] = counts[to_size(starts[s])];
    }
    return fronts;
}

}

Index Supernodes::size() const noexcept
{
    return to_index(parent.size());
}

Index Supernodes::columns(Index s) const noexcept
{
    return starts[to_size(s) + 1] - starts[to_size(s)];
}

Supernodes fundamental(std::span<const Index> parent, std::span<const Index> counts)
{
    std::vector<Index> starts = starts_of(parent, counts);
    std::vector<Index> parents = parents_of(starts, parent);
    std::vector<Index> fronts = fronts_of(starts, counts);
    return {.starts = std::move(starts), .parent = std::move(parents), .fronts = std::move(fronts)};
}

std::vector<Index> amalgamated(const Supernodes &supernodes, Index nemin)
{
    const Children children(supernodes.parent);
    std::vector<Index> sizes(supernodes.parent.size());
    std::vector<Index> owner(supernodes.parent.size());
    std::iota(owner.begin(), owner.end(), Index{0});
    for (Index s = 0; s < supernodes.size(); ++s)
    {
        Index &size = sizes[to_size(s)];
        size = supernodes.columns(s);
        for (const Index c : children.of(s))
        {
            if (sizes[to_size(c)] < nemin && size < nemin)
            {
                size += sizes[to_size(c)];
                owner[to_size(c)] = s;
            }
        }
    }
    for (std::size_t s = owner.size(); s-- > 0;)
    {
        owner[s] = owner[to_size(owner[s])];
    }
    return owner;
}

}
