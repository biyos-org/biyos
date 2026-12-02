#include "linalg/numeric/budget.hpp"

#include "core/numbers.hpp"
#include "linalg/numeric/stack.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <algorithm>
#include <limits>
#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

namespace
{

using symbolic::share_of;

constexpr Offset kLargest = (std::numeric_limits<Offset>::max)();

Offset raised(Offset base, Offset by, Offset cap) noexcept
{
    return base + (std::min)(by, cap - base);
}

Offset padded(Offset base, Real ratio, Offset cap) noexcept
{
    return (std::max)(base, raised(base, share_of(base, ratio), cap));
}

Offset doubled(Offset base, Offset room, Offset cap) noexcept
{
    return raised(room, room - base, room < cap ? cap : kLargest);
}

Offset regrown(Offset base, Offset room, Offset need, Offset cap) noexcept
{
    return need <= room ? room : (std::max)(need, doubled(base, room, cap));
}

Offset projected(Offset base, Offset room, Offset need, Offset done, Offset cap) noexcept
{
    const Real ratio = static_cast<Real>(base) / static_cast<Real>(done);
    Offset target = raised(base, share_of(need - done, ratio), cap);
    if (need > room)
    {
        target = (std::max)(target, doubled(base, room, cap));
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
std::vector<Offset> prefix_of(std::span<const symbolic::Node> nodes, Measure measure)
{
    std::vector<Offset> prefix;
    prefix.reserve(nodes.size());
    Offset sum = 0;
    for (const symbolic::Node &node : nodes)
    {
        sum += measure(node);
        prefix.push_back(sum);
    }
    return prefix;
}

Offset last_of(const std::vector<Offset> &prefix) noexcept
{
    return prefix.empty() ? 0 : prefix.back();
}

}

bool fits(const Room &need, const Room &room) noexcept
{
    return need.values <= room.values && need.rows <= room.rows && need.stack <= room.stack &&
           need.front <= room.front;
}

Budget::Budget(const symbolic::Tree &tree)
    : values_(prefix_of(tree.nodes, values_in)), rows_(prefix_of(tree.nodes, rows_in))
{
    const Index order = tree.permutation.size();
    base_ = {.values = last_of(values_),
             .rows = last_of(rows_),
             .stack = tree.statistics.stack,
             .front = tree.statistics.front};
    cap_ = {.values = Stack::size_of(order),
            .rows = Offset{order} * to_index(tree.nodes.size()),
            .stack = Stack::size_of(order),
            .front = order};
    room_ = {.values = padded(base_.values, tree.slack, cap_.values),
             .rows = padded(base_.rows, tree.slack, cap_.rows),
             .stack = padded(base_.stack, tree.slack, cap_.stack),
             .front = static_cast<Index>(padded(base_.front, tree.slack, cap_.front))};
}

Room Budget::room() const noexcept
{
    return room_;
}

void Budget::grow(const Room &need, Index node) noexcept
{
    const std::size_t at = to_size(node);
    room_ = {.values = projected(base_.values, room_.values, need.values, values_[at], cap_.values),
             .rows = projected(base_.rows, room_.rows, need.rows, rows_[at], cap_.rows),
             .stack = regrown(base_.stack, room_.stack, need.stack, cap_.stack),
             .front =
                 static_cast<Index>(regrown(base_.front, room_.front, need.front, cap_.front))};
}

}
