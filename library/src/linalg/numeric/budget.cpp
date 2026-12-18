#include "linalg/numeric/budget.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/numeric/stack.hpp"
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

Offset projected(Offset base, Offset room, Offset need, Offset done, Offset cap) noexcept
{
    const Real ratio = static_cast<Real>(base) / static_cast<Real>(done);
    Offset target = raised(base, share_of(need - done, ratio), cap);
    if (need > room)
    {
        target = (std::max)(target, enlarged(room, cap));
    }
    return (std::max)({room, need, target});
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
std::vector<Offset> prefix_of(std::span<const Node> nodes,
                              std::span<const Index> list,
                              Measure measure)
{
    std::vector<Offset> prefix;
    prefix.reserve(list.size());
    Offset sum = 0;
    for (const Index node : list)
    {
        sum += measure(nodes[to_size(node)]);
        prefix.push_back(sum);
    }
    return prefix;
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
            held = saturated_sum(held, Stack::size_of(nodes[c].contribution()));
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
        peak = (std::max)(peak, saturated_sum(top, Stack::size_of(at.front)));
        top = saturated_sum(top - incoming[to_size(node)], Stack::size_of(at.contribution()));
    }
    return {.peak = peak, .held = top};
}

Offset last_of(const std::vector<Offset> &prefix) noexcept
{
    return prefix.empty() ? 0 : prefix.back();
}

}

bool fits(const Room &need, const Room &room) noexcept
{
    return need.values <= room.values && need.rows <= room.rows && need.stack <= room.stack &&
           need.held <= room.held && need.front <= room.front;
}

Budget::Budget(const symbolic::Tree &tree, std::span<const Index> nodes, const Footprint &footprint)
    : values_(prefix_of(tree.nodes, nodes, values_in)), rows_(prefix_of(tree.nodes, nodes, rows_in))
{
    const Index order = tree.permutation.size();
    base_ = {.values = last_of(values_),
             .rows = last_of(rows_),
             .stack = footprint.peak,
             .held = footprint.held,
             .front = front_of(tree.nodes, nodes)};
    cap_ = {.values = Stack::size_of(order),
            .rows = Offset{order} * to_index(tree.nodes.size()),
            .stack = Stack::size_of(order),
            .held = Stack::size_of(order),
            .front = order};
    room_ = {.values = padded(base_.values, tree.slack, cap_.values),
             .rows = padded(base_.rows, tree.slack, cap_.rows),
             .stack = padded(base_.stack, tree.slack, cap_.stack),
             .held = padded(base_.held, tree.slack, cap_.held),
             .front = static_cast<Index>(padded(base_.front, tree.slack, cap_.front))};
}

Room Budget::room() const noexcept
{
    return room_;
}

void Budget::grow(const Room &need, Index step) noexcept
{
    const std::size_t at = to_size(step);
    const Offset stack = regrown(room_.stack, need.stack, cap_.stack);
    room_ = {.values = projected(base_.values, room_.values, need.values, values_[at], cap_.values),
             .rows = projected(base_.rows, room_.rows, need.rows, rows_[at], cap_.rows),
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
