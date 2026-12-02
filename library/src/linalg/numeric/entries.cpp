#include "linalg/numeric/entries.hpp"

#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

namespace
{

struct Placed
{
    Index node;
    Entry entry;
};

std::vector<Index> owners_of(std::span<const symbolic::Node> nodes, Index size)
{
    std::vector<Index> owner(to_size(size));
    for (std::size_t s = 0; s < nodes.size(); ++s)
    {
        for (Index k = nodes[s].start; k < nodes[s].stop; ++k)
        {
            owner[to_size(k)] = to_index(s);
        }
    }
    return owner;
}

Index local_of(const symbolic::Node &node, std::span<const Index> rows, Index row)
{
    if (row < node.stop)
    {
        return row - node.start;
    }
    const std::span<const Index> below = rows.subspan(to_size(node.columns()));
    const auto found = std::ranges::lower_bound(below, row);
    return node.columns() + to_index(static_cast<std::size_t>(found - below.begin()));
}

class Builder
{
  public:
    Builder(const Pattern &pattern, const symbolic::Tree &tree);

    std::vector<Placed> placed() const;

  private:
    Placed place(Index i, Index j, Offset p) const;

    const Pattern &pattern_;
    const symbolic::Tree &tree_;
    std::vector<Index> owner_;
};

Builder::Builder(const Pattern &pattern, const symbolic::Tree &tree)
    : pattern_(pattern), tree_(tree), owner_(owners_of(tree.nodes, pattern.size()))
{
}

std::vector<Placed> Builder::placed() const
{
    const std::span<const Offset> starts = pattern_.starts();
    const std::span<const Index> rows = pattern_.rows();
    std::vector<Placed> placed;
    placed.reserve(to_size(pattern_.entries()));
    for (Index j = 0; j < pattern_.size(); ++j)
    {
        for (Offset p = starts[to_size(j)]; p < starts[to_size(j) + 1]; ++p)
        {
            placed.push_back(place(rows[to_size(p)], j, p));
        }
    }
    return placed;
}

Placed Builder::place(Index i, Index j, Offset p) const
{
    const std::span<const Index> inverse = tree_.permutation.inverse();
    const Index a = inverse[to_size(i)];
    const Index b = inverse[to_size(j)];
    const Index column = (std::min)(a, b);
    const Index node = owner_[to_size(column)];
    const symbolic::Node &at = tree_.nodes[to_size(node)];
    const Index row = local_of(at, tree_.fronts.rows(node), (std::max)(a, b));
    return {.node = node, .entry = {.row = row, .column = column - at.start, .source = p}};
}

std::vector<Offset> starts_of(std::span<const Placed> placed, std::size_t nodes)
{
    std::vector<Offset> starts(nodes + 1, 0);
    for (const Placed &item : placed)
    {
        ++starts[to_size(item.node) + 1];
    }
    for (std::size_t s = 0; s < nodes; ++s)
    {
        starts[s + 1] += starts[s];
    }
    return starts;
}

}

Entries::Entries(const Pattern &pattern, const symbolic::Tree &tree)
{
    const std::vector<Placed> placed = Builder(pattern, tree).placed();
    starts_ = starts_of(placed, tree.nodes.size());
    entries_.resize(placed.size());
    std::vector<Offset> next(starts_.begin(), starts_.end() - 1);
    for (const Placed &item : placed)
    {
        entries_[to_size(next[to_size(item.node)]++)] = item.entry;
    }
}

std::span<const Entry> Entries::of(Index node) const noexcept
{
    return slice(std::span<const Entry>(entries_), starts_, to_size(node));
}

}
