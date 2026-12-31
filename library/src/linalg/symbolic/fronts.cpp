#include "linalg/symbolic/fronts.hpp"

#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/columns/adjacency.hpp"
#include "linalg/symbolic/forest.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

namespace
{

struct Lists
{
    std::vector<Offset> &starts;
    std::vector<Index> &rows;
    std::vector<Offset> &map_starts;
    std::vector<Index> &map;
};

std::vector<Index> parents_of(std::span<const Node> nodes)
{
    std::vector<Index> parent(nodes.size());
    for (std::size_t node = 0; node < nodes.size(); ++node)
    {
        parent[node] = nodes[node].parent;
    }
    return parent;
}

class Builder
{
  public:
    Builder(std::span<const Node> nodes,
            const Adjacency &graph,
            const Permutation &order,
            Lists lists);

    void build();

  private:
    std::span<const Node> nodes_;
    const Adjacency &graph_;
    const Permutation &order_;
    Lists lists_;
    Children children_;
    std::vector<Index> seen_;
    std::vector<Index> places_;

    const Node &at(Index node) const noexcept;
    std::span<const Index> rows(Index node) const noexcept;
    std::span<Index> map(Index node) noexcept;
    void reserve();
    void add(Index row, Index node);
    void add_columns(Index node);
    void add_entries(Index node);
    void add_child(Index node, Index child);
    void close(Index node);
    void locate(Index node);
    void place(Index child);
};

Builder::Builder(std::span<const Node> nodes,
                 const Adjacency &graph,
                 const Permutation &order,
                 Lists lists)
    : nodes_(nodes), graph_(graph), order_(order), lists_(lists), children_(parents_of(nodes)),
      seen_(to_size(order.size()), kRoot), places_(to_size(order.size()))
{
}

void Builder::build()
{
    reserve();
    for (Index node = 0; node < to_index(nodes_.size()); ++node)
    {
        add_columns(node);
        add_entries(node);
        for (const Index child : children_.of(node))
        {
            add_child(node, child);
        }
        close(node);
        locate(node);
        for (const Index child : children_.of(node))
        {
            place(child);
        }
    }
}

const Node &Builder::at(Index node) const noexcept
{
    return nodes_[to_size(node)];
}

std::span<const Index> Builder::rows(Index node) const noexcept
{
    return slice(std::span<const Index>(lists_.rows), lists_.starts, to_size(node));
}

std::span<Index> Builder::map(Index node) noexcept
{
    return slice(std::span<Index>(lists_.map), lists_.map_starts, to_size(node));
}

void Builder::reserve()
{
    Offset fronts = 0;
    Offset below = 0;
    for (const Node &node : nodes_)
    {
        fronts += node.front;
        below += node.contribution();
    }
    lists_.starts.assign(1, 0);
    lists_.map_starts.assign(1, 0);
    lists_.starts.reserve(nodes_.size() + 1);
    lists_.map_starts.reserve(nodes_.size() + 1);
    lists_.rows.reserve(to_size(fronts));
    lists_.map.reserve(to_size(below));
}

void Builder::add(Index row, Index node)
{
    if (seen_[to_size(row)] != node)
    {
        seen_[to_size(row)] = node;
        lists_.rows.push_back(row);
    }
}

void Builder::add_columns(Index node)
{
    for (Index k = at(node).start; k < at(node).stop; ++k)
    {
        add(k, node);
    }
}

void Builder::add_entries(Index node)
{
    for (Index k = at(node).start; k < at(node).stop; ++k)
    {
        for (const Index i : graph_.neighbours(order_.order()[to_size(k)]))
        {
            const Index row = order_.inverse()[to_size(i)];
            if (row >= at(node).stop)
            {
                add(row, node);
            }
        }
    }
}

void Builder::add_child(Index node, Index child)
{
    const Offset stop = lists_.starts[to_size(child) + 1];
    for (Offset k = lists_.starts[to_size(child)] + at(child).columns(); k < stop; ++k)
    {
        add(lists_.rows[to_size(k)], node);
    }
}

void Builder::close(Index node)
{
    const Offset start = lists_.starts.back();
    const Offset stop = to_offset(lists_.rows.size());
    std::sort(lists_.rows.begin() + start + at(node).columns(), lists_.rows.end());
    lists_.starts.push_back(stop);
    lists_.map_starts.push_back(lists_.map_starts.back() + stop - start - at(node).columns());
    lists_.map.resize(to_size(lists_.map_starts.back()));
}

void Builder::locate(Index node)
{
    const std::span<const Index> front = rows(node);
    for (std::size_t q = 0; q < front.size(); ++q)
    {
        places_[to_size(front[q])] = to_index(q);
    }
}

void Builder::place(Index child)
{
    const std::span<const Index> below = rows(child).subspan(to_size(at(child).columns()));
    const std::span<Index> positions = map(child);
    for (std::size_t i = 0; i < below.size(); ++i)
    {
        positions[i] = places_[to_size(below[i])];
    }
}

}

Fronts::Fronts(std::span<const Node> nodes, const Adjacency &graph, const Permutation &order)
{
    Builder(nodes, graph, order, {starts_, rows_, map_starts_, map_}).build();
}

Index Fronts::size() const noexcept
{
    return to_index(starts_.size() - 1);
}

std::span<const Index> Fronts::rows(Index node) const noexcept
{
    return slice(std::span<const Index>(rows_), starts_, to_size(node));
}

std::span<const Index> Fronts::map(Index node) const noexcept
{
    return slice(std::span<const Index>(map_), map_starts_, to_size(node));
}

}
