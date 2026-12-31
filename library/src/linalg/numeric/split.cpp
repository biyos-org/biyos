#include "linalg/numeric/split.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

namespace
{

using symbolic::kRoot;
using symbolic::saturated_sum;

constexpr Offset kParts = 256;
constexpr Offset kRoom = 8;

struct Subtrees
{
    std::vector<Offset> flops;
    std::vector<Index> sizes;
};

struct Group
{
    Index first;
    Index last;
    Index parent;
    Offset flops;
};

Subtrees subtrees_of(std::span<const symbolic::Node> nodes, std::span<const Offset> flops)
{
    Subtrees subtrees{.flops = std::vector<Offset>(nodes.size(), 0),
                      .sizes = std::vector<Index>(nodes.size(), 1)};
    for (std::size_t s = 0; s < nodes.size(); ++s)
    {
        subtrees.flops[s] = saturated_sum(subtrees.flops[s], flops[s]);
        const Index parent = nodes[s].parent;
        if (parent != kRoot)
        {
            const std::size_t p = to_size(parent);
            subtrees.flops[p] = saturated_sum(subtrees.flops[p], subtrees.flops[s]);
            subtrees.sizes[p] += subtrees.sizes[s];
        }
    }
    return subtrees;
}

Offset total_of(std::span<const symbolic::Node> nodes, const Subtrees &subtrees)
{
    Offset total = 0;
    for (std::size_t s = 0; s < nodes.size(); ++s)
    {
        if (nodes[s].parent == kRoot)
        {
            total = saturated_sum(total, subtrees.flops[s]);
        }
    }
    return total;
}

bool widens(const Group &group, const Group &unit, Offset limit) noexcept
{
    return group.parent == unit.parent && group.last + 1 == unit.first &&
           saturated_sum(group.flops, unit.flops) <= limit;
}

std::vector<Group> groups_of(std::span<const symbolic::Node> nodes,
                             const Subtrees &subtrees,
                             Offset limit)
{
    std::vector<Group> groups;
    for (std::size_t s = 0; s < nodes.size(); ++s)
    {
        const Index parent = nodes[s].parent;
        const bool small = subtrees.flops[s] <= limit;
        if (!small || (parent != kRoot && subtrees.flops[to_size(parent)] <= limit))
        {
            continue;
        }
        const Index last = to_index(s);
        const Group unit{.first = last - subtrees.sizes[s] + 1,
                         .last = last,
                         .parent = parent,
                         .flops = subtrees.flops[s]};
        if (!groups.empty() && widens(groups.back(), unit, limit))
        {
            groups.back().last = last;
            groups.back().flops = saturated_sum(groups.back().flops, unit.flops);
            continue;
        }
        groups.push_back(unit);
    }
    return groups;
}

Offset limit_of(Offset grain, Offset total) noexcept
{
    const Offset room = grain > kLargestOffset / kRoom ? kLargestOffset : grain * kRoom;
    return (std::max)(room, total / kParts);
}

std::vector<Group> tasks_of(std::span<const symbolic::Node> nodes,
                            std::span<const Offset> flops,
                            Offset grain)
{
    const Subtrees subtrees = subtrees_of(nodes, flops);
    const Offset total = total_of(nodes, subtrees);
    const Offset limit = limit_of(grain, total);
    if (total <= limit)
    {
        return {};
    }
    std::vector<Group> groups = groups_of(nodes, subtrees, limit);
    std::erase_if(groups, [grain](const Group &group) { return group.flops < grain; });
    return groups;
}

}

Split::Split(std::span<const symbolic::Node> nodes, std::span<const Offset> flops, Offset grain)
{
    const std::vector<Group> tasks = tasks_of(nodes, flops, grain);
    const Index top = to_index(tasks.size());
    owners_.assign(nodes.size(), top);
    nodes_.reserve(nodes.size());
    starts_.assign(1, 0);
    for (std::size_t t = 0; t < tasks.size(); ++t)
    {
        for (Index node = tasks[t].first; node <= tasks[t].last; ++node)
        {
            owners_[to_size(node)] = to_index(t);
            nodes_.push_back(node);
        }
        starts_.push_back(to_index(nodes_.size()));
    }
    for (std::size_t s = 0; s < nodes.size(); ++s)
    {
        if (owners_[s] == top)
        {
            nodes_.push_back(to_index(s));
        }
    }
    starts_.push_back(to_index(nodes_.size()));
}

Index Split::tasks() const noexcept
{
    return to_index(starts_.size()) - 2;
}

Index Split::top() const noexcept
{
    return tasks();
}

Index Split::owner(Index node) const noexcept
{
    return owners_[to_size(node)];
}

std::span<const Index> Split::shelf(Index shelf) const noexcept
{
    const std::size_t start = to_size(starts_[to_size(shelf)]);
    const std::size_t stop = to_size(starts_[to_size(shelf) + 1]);
    return std::span<const Index>(nodes_).subspan(start, stop - start);
}

}
