#include "linalg/numeric/solve/cut.hpp"

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/statistics.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

namespace biyos::linalg::numeric
{

namespace
{

using symbolic::Children;
using symbolic::kRoot;
using symbolic::Node;
using symbolic::saturated_sum;

constexpr Offset kParts = 256;
constexpr Offset kShare = 8;
constexpr Offset kMoves = 3;

class Grouping
{
  public:
    Grouping(std::span<const Node> nodes, const Children &children, const Costs &costs);

    std::vector<Index> leaders();

  private:
    void weigh();
    void close(Index front);
    void join(Index piece, Index leader) noexcept;
    std::vector<Index> packed(std::span<const Index> children, Offset least);
    std::vector<Index> large_of(Index front) const;
    bool small(Index node) const noexcept;
    bool fits(Index piece, Index other) const noexcept;

    std::span<const Node> nodes_;
    const Children &children_;
    Costs costs_;
    Offset limit_ = 0;
    std::vector<Offset> pieces_;
    std::vector<Offset> subtrees_;
    std::vector<Index> leaders_;
};

Grouping::Grouping(std::span<const Node> nodes, const Children &children, const Costs &costs)
    : nodes_(nodes), children_(children), costs_(costs), leaders_(nodes.size())
{
    std::iota(leaders_.begin(), leaders_.end(), 0);
    weigh();
}

void Grouping::weigh()
{
    for (const Node &node : nodes_)
    {
        pieces_.push_back(saturated_sum(stored_of(node), node.front));
    }
    subtrees_ = pieces_;
    Offset total = 0;
    for (std::size_t s = 0; s < nodes_.size(); ++s)
    {
        const Index parent = nodes_[s].parent;
        Offset &above = parent == kRoot ? total : subtrees_[to_size(parent)];
        above = saturated_sum(above, subtrees_[s]);
    }
    limit_ = total < costs_.tree ? total : (std::max)(kShare * costs_.part, total / kParts);
}

std::vector<Index> Grouping::leaders()
{
    for (Index front = 0; front < children_.size(); ++front)
    {
        if (!small(front))
        {
            close(front);
            continue;
        }
        for (const Index child : children_.of(front))
        {
            join(child, front);
        }
    }
    packed(children_.roots(), 0);
    return leaders_;
}

void Grouping::close(Index front)
{
    const Offset least = kShare * (costs_.part + kMoves * nodes_[to_size(front)].front);
    std::vector<Index> groups = packed(children_.of(front), least);
    if (!groups.empty() && pieces_[to_size(groups.back())] < least)
    {
        join(groups.back(), front);
        groups.pop_back();
    }
    const std::vector<Index> large = large_of(front);
    if (large.size() + groups.size() == 1)
    {
        join(large.empty() ? groups.front() : large.front(), front);
    }
    else if (large.size() == 1 && fits(large.front(), front))
    {
        join(large.front(), front);
    }
}

void Grouping::join(Index piece, Index leader) noexcept
{
    leaders_[to_size(piece)] = leader;
    Offset &cost = pieces_[to_size(leader)];
    cost = saturated_sum(cost, pieces_[to_size(piece)]);
}

std::vector<Index> Grouping::packed(std::span<const Index> children, Offset least)
{
    std::vector<Index> groups;
    for (const Index child : children)
    {
        if (!small(child))
        {
            continue;
        }
        if (!groups.empty() &&
            (pieces_[to_size(groups.back())] < least || fits(groups.back(), child)))
        {
            join(groups.back(), child);
            groups.pop_back();
        }
        groups.push_back(child);
    }
    return groups;
}

std::vector<Index> Grouping::large_of(Index front) const
{
    std::vector<Index> large;
    const auto wide = [&](Index child) { return !small(child); };
    std::ranges::copy_if(children_.of(front), std::back_inserter(large), wide);
    return large;
}

bool Grouping::small(Index node) const noexcept
{
    return subtrees_[to_size(node)] <= limit_;
}

bool Grouping::fits(Index piece, Index other) const noexcept
{
    return saturated_sum(pieces_[to_size(piece)], pieces_[to_size(other)]) <= limit_;
}

}

Cut::Cut(std::span<const Node> nodes, const Children &children, const Costs &costs)
    : Cut(parts_of(nodes, Grouping(nodes, children, costs).leaders()))
{
}

Cut::Cut(Parts parts) : parts_(std::move(parts)), nodes_(parts_.owners), below_(parts_.above) {}

Cut::Parts Cut::parts_of(std::span<const Node> nodes, std::span<const Index> leaders)
{
    Parts parts{.owners = std::vector<Index>(nodes.size()),
                .above = std::vector<Index>(nodes.size(), kRoot)};
    for (std::size_t s = 0; s < nodes.size(); ++s)
    {
        if (to_size(leaders[s]) == s)
        {
            parts.above[to_size(parts.size)] = nodes[s].parent;
            parts.owners[s] = parts.size++;
        }
    }
    for (std::size_t s = nodes.size(); s-- > 0;)
    {
        parts.owners[s] = parts.owners[to_size(leaders[s])];
    }
    return parts;
}

Index Cut::parts() const noexcept
{
    return parts_.size;
}

Index Cut::above(Index part) const noexcept
{
    return parts_.above[to_size(part)];
}

std::span<const Index> Cut::nodes(Index part) const noexcept
{
    return nodes_.of(part);
}

std::span<const Index> Cut::below(Index node) const noexcept
{
    return below_.of(node);
}

}
