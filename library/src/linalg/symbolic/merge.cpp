#include "linalg/symbolic/merge.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/columns/counts.hpp"
#include "linalg/symbolic/flops.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/sources.hpp"
#include "linalg/symbolic/supernodes.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

namespace biyos::linalg::symbolic
{

namespace
{

struct Group
{
    Index columns;
    Index below;
    Offset held;
    Offset added = 0;
    bool settled = false;
    bool pending = false;

    Index front() const noexcept { return columns + below; }
};

class Merge
{
  public:
    Merge(const Supernodes &supernodes, const Counts &counts, const Costs &costs);

    std::vector<Index> run();

  private:
    Group &at(Index s) noexcept;
    void visit(Index s);
    void offer(Index child, Index parent);
    Offset added_by(const Group &child, Index rows) const noexcept;
    Offset saved_by(const Group &child) const noexcept;

    Costs costs_;
    Offset room_;
    Children children_;
    std::vector<Group> groups_;
    std::vector<Index> owner_;
};

Offset closing_of(Index below, bool pending, const Costs &costs) noexcept
{
    const Offset entry = pending ? costs.addition : costs.block;
    return saturated_sum(costs.front, saturated_product(entry, triangle_of(below)));
}

Node resized(const Node &planned, const Grown &grown) noexcept
{
    Node node = planned;
    node.stop = node.start + grown.columns;
    node.front = grown.front;
    return node;
}

Offset summing_of(const Node &planned, const Grown &grown, const Costs &costs) noexcept
{
    const Index pivots = (std::max)(planned.columns(), grown.closed ? grown.columns : 0);
    const bool summed = planned.pending && pivots > 1;
    return summed ? saturated_product(costs.addition, triangle_of(planned.contribution())) : 0;
}

Offset factoring_of(const Node &node, Offset entries, const Costs &costs) noexcept
{
    const Offset eliminated = saturated_sum(flops_of(node), saturated_product(costs.fill, entries));
    return saturated_sum(eliminated, closing_of(node.contribution(), node.pending, costs));
}

Offset solving_of(Index front, Offset entries, const Costs &costs) noexcept
{
    const Offset read = saturated_product(costs.solve, entries);
    return saturated_product(2, saturated_sum(saturated_product(costs.addition, front), read));
}

Offset room_of(const Supernodes &supernodes, const Counts &counts)
{
    Index largest = 0;
    for (const Index front : supernodes.fronts)
    {
        largest = (std::max)(largest, front);
    }
    const Offset factor = std::accumulate(counts.columns.begin(), counts.columns.end(), Offset{0});
    return saturated_sum(factor, area_of({largest, largest}));
}

Offset held_by(const Supernodes &supernodes, const Counts &counts, Index s) noexcept
{
    Offset held = 0;
    for (Index j = supernodes.starts[to_size(s)]; j < supernodes.starts[to_size(s) + 1]; ++j)
    {
        held += Offset{counts.columns[to_size(j)]} - counts.rows[to_size(j)];
    }
    return held;
}

std::vector<Group> groups_of(const Supernodes &supernodes, const Counts &counts)
{
    std::vector<Group> groups;
    groups.reserve(supernodes.fronts.size());
    for (Index s = 0; s < supernodes.size(); ++s)
    {
        const Index columns = supernodes.columns(s);
        groups.push_back({.columns = columns,
                          .below = supernodes.fronts[to_size(s)] - columns,
                          .held = held_by(supernodes, counts, s)});
    }
    return groups;
}

Merge::Merge(const Supernodes &supernodes, const Counts &counts, const Costs &costs)
    : costs_(costs), room_(room_of(supernodes, counts)), children_(supernodes.parent),
      groups_(groups_of(supernodes, counts)), owner_(supernodes.parent.size())
{
    std::iota(owner_.begin(), owner_.end(), Index{0});
}

std::vector<Index> Merge::run()
{
    for (Index s = 0; s < children_.size(); ++s)
    {
        visit(s);
    }
    for (std::size_t s = owner_.size(); s-- > 0;)
    {
        owner_[s] = owner_[to_size(owner_[s])];
    }
    return std::move(owner_);
}

Group &Merge::at(Index s) noexcept
{
    return groups_[to_size(s)];
}

void Merge::visit(Index s)
{
    const std::span<Index> children = children_.of(s);
    const auto below = [this](Index child) { return at(child).below; };
    std::ranges::stable_sort(children, std::ranges::greater{}, below);
    for (const Index child : children)
    {
        offer(child, s);
    }
    Group &group = at(s);
    const Offset own = Offset{group.columns} * group.below;
    group.pending = !group.settled && replaces((std::max)(group.held, own), group.below);
}

void Merge::offer(Index child, Index parent)
{
    const Group &from = at(child);
    Group &to = at(parent);
    const Index rows = to.front() + from.columns;
    const Offset added = saturated_sum(from.added, added_by(from, rows));
    const bool joins = added < saved_by(from) && area_of({rows, rows}) <= room_;
    to.held += from.held;
    to.settled = to.settled || (joins ? from.settled : !from.pending);
    if (joins)
    {
        owner_[to_size(child)] = parent;
        to.columns += from.columns;
        to.added = (std::max)(to.added, added);
    }
}

Offset Merge::added_by(const Group &child, Index rows) const noexcept
{
    const Offset zeros = (Offset{rows} - child.front()) * child.columns;
    return saturated_sum(extra_of(child.columns, child.front(), rows),
                         saturated_product(costs_.fill, zeros));
}

Offset Merge::saved_by(const Group &child) const noexcept
{
    return closing_of(child.below, child.pending, costs_);
}

}

void Load::add(const Load &load) noexcept
{
    factor = saturated_sum(factor, load.factor);
    side = saturated_sum(side, load.side);
}

void Load::remove(const Load &load) noexcept
{
    factor = saturated_difference(factor, load.factor);
    side = saturated_difference(side, load.side);
}

Offset Load::total(Offset sides) const noexcept
{
    return saturated_sum(factor, saturated_product(side, sides));
}

Load load_of(const Node &planned, const Grown &grown, const Costs &costs) noexcept
{
    const Node node = resized(planned, grown);
    const Offset entries = triangle_of(node.front) - triangle_of(node.contribution());
    const Offset factoring = factoring_of(node, entries, costs);
    return {.factor = saturated_sum(factoring, summing_of(planned, grown, costs)),
            .side = solving_of(node.front, entries, costs)};
}

Load load_of(const Node &node, const Costs &costs) noexcept
{
    return load_of(node, {.columns = node.columns(), .front = node.front, .closed = true}, costs);
}

Load load_of(std::span<const Node> nodes, const Costs &costs) noexcept
{
    Load load;
    for (const Node &node : nodes)
    {
        load.add(load_of(node, costs));
    }
    return load;
}

std::vector<Index> merged(const Supernodes &supernodes, const Counts &counts, const Costs &costs)
{
    return Merge(supernodes, counts, costs).run();
}

}
