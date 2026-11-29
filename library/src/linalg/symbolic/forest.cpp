#include "linalg/symbolic/forest.hpp"

#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "linalg/sparse/permutation.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

namespace
{

std::size_t list_of(Index parent, std::size_t roots) noexcept
{
    return parent == kRoot ? roots : to_size(parent);
}

}

Children::Children(std::span<const Index> parent)
    : starts_(parent.size() + 2, 0), items_(parent.size())
{
    const std::size_t roots = parent.size();
    for (const Index p : parent)
    {
        ++starts_[list_of(p, roots) + 1];
    }
    for (std::size_t k = 1; k < starts_.size(); ++k)
    {
        starts_[k] += starts_[k - 1];
    }
    std::vector<Offset> next(starts_.begin(), starts_.end() - 1);
    for (std::size_t node = 0; node < parent.size(); ++node)
    {
        const std::size_t list = list_of(parent[node], roots);
        items_[to_size(next[list]++)] = to_index(node);
    }
}

Index Children::size() const noexcept
{
    return to_index(items_.size());
}

std::span<const Index> Children::of(Index node) const noexcept
{
    return slice(std::span<const Index>(items_), starts_, to_size(node));
}

std::span<Index> Children::of(Index node) noexcept
{
    return slice(std::span<Index>(items_), starts_, to_size(node));
}

std::span<const Index> Children::roots() const noexcept
{
    return of(size());
}

std::vector<Index> postorder(const Children &children)
{
    std::vector<Index> order;
    std::vector<Index> path;
    std::vector<std::size_t> next(to_size(children.size()), 0);
    order.reserve(to_size(children.size()));
    path.reserve(to_size(children.size()));
    for (const Index root : children.roots())
    {
        path.push_back(root);
        while (!path.empty())
        {
            const Index node = path.back();
            const std::span<const Index> below = children.of(node);
            std::size_t &k = next[to_size(node)];
            if (k < below.size())
            {
                path.push_back(below[k++]);
                continue;
            }
            order.push_back(node);
            path.pop_back();
        }
    }
    return order;
}

std::vector<Index> relabelled(std::span<const Index> parent, const Permutation &order)
{
    const std::span<const Index> ranks = order.inverse();
    std::vector<Index> moved(parent.size());
    for (std::size_t k = 0; k < parent.size(); ++k)
    {
        const Index p = parent[to_size(order.order()[k])];
        moved[k] = p == kRoot ? kRoot : ranks[to_size(p)];
    }
    return moved;
}

}
