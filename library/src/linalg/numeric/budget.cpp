#include "linalg/numeric/budget.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/symbolic/analyse.hpp"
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
using symbolic::Node;
using symbolic::saturated_sum;
using symbolic::share_of;

constexpr Real kGrowth = 2.0;

Offset raised(Offset base, Offset by, Offset cap) noexcept
{
    return base + (std::min)(by, cap - base);
}

Offset padded(Offset base, Real ratio, Offset cap) noexcept
{
    return (std::max)(base, raised(base, share_of(base, ratio), cap));
}

Offset enlarged(Offset room, Offset cap) noexcept
{
    return raised(room, share_of(room, kGrowth - 1.0), room < cap ? cap : kLargestOffset);
}

Offset regrown(Offset room, Offset need, Offset cap) noexcept
{
    return need <= room ? room : (std::max)(need, enlarged(room, cap));
}

Offset values_in(const symbolic::Node &node) noexcept
{
    return Offset{node.front} * node.columns();
}

Offset rows_in(const symbolic::Node &node) noexcept
{
    return node.front;
}

template <typename Measure>
Offset total_of(std::span<const Node> nodes, std::span<const Index> list, Measure measure) noexcept
{
    Offset total = 0;
    for (const Index node : list)
    {
        total += measure(nodes[to_size(node)]);
    }
    return total;
}

Shape block_of(const Node &node) noexcept
{
    return {.rows = node.contribution(), .columns = node.contribution()};
}

Index front_of(std::span<const Node> nodes, std::span<const Index> list) noexcept
{
    Index front = 0;
    for (const Index node : list)
    {
        front = (std::max)(front, nodes[to_size(node)].front);
    }
    return front;
}

std::vector<Offset> incoming_of(std::span<const Node> nodes, const Split &split)
{
    std::vector<Offset> incoming(nodes.size(), 0);
    for (std::size_t c = 0; c < nodes.size(); ++c)
    {
        const Index parent = nodes[c].parent;
        if (parent != kRoot && split.owner(parent) == split.owner(to_index(c)))
        {
            Offset &held = incoming[to_size(parent)];
            held = saturated_sum(held, area_of(block_of(nodes[c])));
        }
    }
    return incoming;
}

Footprint footprint_of(std::span<const Node> nodes,
                       std::span<const Offset> incoming,
                       std::span<const Index> list) noexcept
{
    Offset top = 0;
    Offset peak = 0;
    for (const Index node : list)
    {
        const Node &at = nodes[to_size(node)];
        peak = (std::max)(peak, saturated_sum(top, area_of({at.front, at.front})));
        top = saturated_sum(top - incoming[to_size(node)], area_of(block_of(at)));
    }
    return {.peak = peak, .held = top};
}

}

bool fits(const Room &need, const Room &room) noexcept
{
    return need.values <= room.values && need.rows <= room.rows && need.stack <= room.stack &&
           need.held <= room.held && need.front <= room.front;
}

Budget::Budget(const symbolic::Tree &tree, std::span<const Index> nodes, const Footprint &footprint)
{
    const Index order = tree.permutation.size();
    const Room base{.values = total_of(tree.nodes, nodes, values_in),
                    .rows = total_of(tree.nodes, nodes, rows_in),
                    .stack = footprint.peak,
                    .held = footprint.held,
                    .front = front_of(tree.nodes, nodes)};
    cap_ = {.values = area_of({order, order}),
            .rows = Offset{order} * to_index(tree.nodes.size()),
            .stack = area_of({order, order}),
            .held = area_of({order, order}),
            .front = order};
    room_ = {.values = padded(base.values, tree.slack, cap_.values),
             .rows = padded(base.rows, tree.slack, cap_.rows),
             .stack = padded(base.stack, tree.slack, cap_.stack),
             .held = padded(base.held, tree.slack, cap_.held),
             .front = static_cast<Index>(padded(base.front, tree.slack, cap_.front))};
}

Room Budget::room() const noexcept
{
    return room_;
}

void Budget::grow(const Room &need) noexcept
{
    const Offset stack = regrown(room_.stack, need.stack, cap_.stack);
    room_ = {.values = regrown(room_.values, need.values, cap_.values),
             .rows = regrown(room_.rows, need.rows, cap_.rows),
             .stack = stack,
             .held = (std::min)(regrown(room_.held, need.held, cap_.held), stack),
             .front = static_cast<Index>(regrown(room_.front, need.front, cap_.front))};
}

std::vector<Budget> budgets_of(const symbolic::Tree &tree, const Split &split)
{
    const std::vector<Offset> incoming = incoming_of(tree.nodes, split);
    std::vector<Budget> budgets;
    budgets.reserve(to_size(split.top()) + 1);
    for (Index shelf = 0; shelf <= split.top(); ++shelf)
    {
        const std::span<const Index> nodes = split.shelf(shelf);
        budgets.emplace_back(tree, nodes, footprint_of(tree.nodes, incoming, nodes));
    }
    return budgets;
}

}
