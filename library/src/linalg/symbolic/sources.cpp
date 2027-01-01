#include "linalg/symbolic/sources.hpp"

#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/fronts.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace biyos::linalg::symbolic
{

namespace
{

struct Live
{
    Index node;
    Index from;
    Index next;
};

class Walk
{
  public:
    Walk(std::span<Node> nodes, const Fronts &fronts);

    Sources run();

  private:
    const Node &at(Index node) const noexcept;
    std::size_t base_of(Index node) const noexcept;
    bool settled(Index node) const noexcept;
    void visit(Index node);
    void advance(Index stop, std::span<Live> tail) const noexcept;
    Offset held_by(Index node, std::span<const Live> tail) const noexcept;
    void list(Index node, std::span<const Live> tail);
    void carry(Index node, std::size_t base);

    std::span<Node> nodes_;
    const Fronts &fronts_;
    Children children_;
    std::vector<std::size_t> bases_;
    std::vector<Live> live_;
    std::vector<Offset> starts_{0};
    std::vector<Source> items_;
};

Walk::Walk(std::span<Node> nodes, const Fronts &fronts)
    : nodes_(nodes), fronts_(fronts), children_(parents_of(nodes)), bases_(nodes.size())
{
}

Sources Walk::run()
{
    for (Index node = 0; node < to_index(nodes_.size()); ++node)
    {
        visit(node);
    }
    return {std::move(starts_), std::move(items_)};
}

const Node &Walk::at(Index node) const noexcept
{
    return nodes_[to_size(node)];
}

std::size_t Walk::base_of(Index node) const noexcept
{
    const std::span<const Index> children = children_.of(node);
    return children.empty() ? live_.size() : bases_[to_size(children.front())];
}

bool Walk::settled(Index node) const noexcept
{
    const auto pending = [this](Index child) { return at(child).pending; };
    return !std::ranges::all_of(children_.of(node), pending);
}

void Walk::visit(Index node)
{
    const std::size_t base = base_of(node);
    const std::span<Live> tail = std::span(live_).subspan(base);
    advance(at(node).stop, tail);
    bases_[to_size(node)] = base;
    nodes_[to_size(node)].pending =
        !settled(node) && replaces(held_by(node, tail), at(node).contribution());
    list(node, tail);
    carry(node, base);
}

void Walk::advance(Index stop, std::span<Live> tail) const noexcept
{
    for (Live &live : tail)
    {
        const std::span<const Index> rows = fronts_.rows(live.node).subspan(to_size(live.from));
        const auto past = std::ranges::lower_bound(rows, stop);
        live.next = live.from + static_cast<Index>(past - rows.begin());
    }
}

Offset Walk::held_by(Index node, std::span<const Live> tail) const noexcept
{
    Offset held = Offset{at(node).columns()} * at(node).contribution();
    for (const Live &live : tail)
    {
        const Offset left = at(live.node).front - live.next;
        held = saturated_sum(held, left * at(live.node).columns());
    }
    return held;
}

void Walk::list(Index node, std::span<const Live> tail)
{
    for (const Live &live : tail)
    {
        const Index to = at(node).pending ? live.next : at(live.node).front;
        if (to > live.from)
        {
            items_.push_back({.node = live.node, .from = live.from, .to = to});
        }
    }
    starts_.push_back(to_offset(items_.size()));
}

void Walk::carry(Index node, std::size_t base)
{
    if (!at(node).pending)
    {
        live_.resize(base);
        return;
    }
    std::size_t kept = base;
    for (std::size_t k = base; k < live_.size(); ++k)
    {
        const Live live = live_[k];
        if (live.next < at(live.node).front)
        {
            live_[kept++] = {.node = live.node, .from = live.next, .next = live.next};
        }
    }
    live_.resize(kept);
    if (at(node).contribution() > 0)
    {
        const Index columns = at(node).columns();
        live_.push_back({.node = node, .from = columns, .next = columns});
    }
}

}

Offset triangle_of(Index order) noexcept
{
    return Offset{order} * (Offset{order} + 1) / 2;
}

bool replaces(Offset held, Index below) noexcept
{
    return held <= triangle_of(below);
}

Sources::Sources(std::vector<Offset> starts, std::vector<Source> items) noexcept
    : starts_(std::move(starts)), items_(std::move(items))
{
}

std::span<const Source> Sources::of(Index node) const noexcept
{
    return slice(std::span<const Source>(items_), starts_, to_size(node));
}

Sources postpone(std::span<Node> nodes, const Fronts &fronts)
{
    return Walk(nodes, fronts).run();
}

}
