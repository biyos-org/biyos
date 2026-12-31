#include "linalg/symbolic/columns/counts.hpp"

#include "core/numbers.hpp"
#include "linalg/symbolic/columns/adjacency.hpp"
#include "linalg/symbolic/forest.hpp"

#include <cstddef>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

namespace biyos::linalg::symbolic
{

namespace
{

constexpr Index kNone = -1;

class Leaves
{
  public:
    explicit Leaves(std::span<const Index> parent);

    void visit(Index j, std::span<const Index> rows);
    void finish(Index j) noexcept;
    Counts counts() &&;

  private:
    void meet(Index i, Index j);
    Index find(Index node) noexcept;

    std::span<const Index> parent_;
    std::vector<Index> lowest_;
    std::vector<Index> level_;
    std::vector<Index> previous_;
    std::vector<Index> leaf_;
    std::vector<Index> set_;
    std::vector<Index> delta_;
    std::vector<Index> rows_;
};

std::vector<Index> lowest_of(std::span<const Index> parent)
{
    std::vector<Index> lowest(parent.size(), kNone);
    for (std::size_t j = 0; j < parent.size(); ++j)
    {
        if (lowest[j] == kNone)
        {
            lowest[j] = to_index(j);
        }
        const Index p = parent[j];
        if (p != kRoot && lowest[to_size(p)] == kNone)
        {
            lowest[to_size(p)] = lowest[j];
        }
    }
    return lowest;
}

std::vector<Index> levels_of(std::span<const Index> parent)
{
    std::vector<Index> level(parent.size(), 0);
    for (std::size_t j = parent.size(); j-- > 0;)
    {
        const Index p = parent[j];
        level[j] = p == kRoot ? 0 : level[to_size(p)] + 1;
    }
    return level;
}

Leaves::Leaves(std::span<const Index> parent)
    : parent_(parent), lowest_(lowest_of(parent)), level_(levels_of(parent)),
      previous_(parent.size(), kNone), leaf_(parent.size(), kNone), set_(parent.size()),
      delta_(parent.size(), 0), rows_(parent.size(), 1)
{
    std::iota(set_.begin(), set_.end(), Index{0});
}

void Leaves::visit(Index j, std::span<const Index> rows)
{
    meet(j, j);
    for (const Index i : rows)
    {
        if (i > j)
        {
            meet(i, j);
        }
    }
}

void Leaves::meet(Index i, Index j)
{
    const std::size_t row = to_size(i);
    if (lowest_[to_size(j)] > previous_[row])
    {
        ++delta_[to_size(j)];
        Index top = i;
        if (leaf_[row] != kNone)
        {
            top = find(leaf_[row]);
            --delta_[to_size(top)];
        }
        rows_[row] += level_[to_size(j)] - level_[to_size(top)];
        leaf_[row] = j;
    }
    previous_[row] = j;
}

Index Leaves::find(Index node) noexcept
{
    Index top = node;
    while (set_[to_size(top)] != top)
    {
        top = set_[to_size(top)];
    }
    while (set_[to_size(node)] != top)
    {
        const Index next = set_[to_size(node)];
        set_[to_size(node)] = top;
        node = next;
    }
    return top;
}

void Leaves::finish(Index j) noexcept
{
    const Index p = parent_[to_size(j)];
    if (p != kRoot)
    {
        set_[to_size(j)] = p;
    }
}

Counts Leaves::counts() &&
{
    std::vector<Index> columns = std::move(delta_);
    for (std::size_t j = 0; j < columns.size(); ++j)
    {
        const Index p = parent_[j];
        if (p != kRoot)
        {
            columns[to_size(p)] += columns[j] - 1;
        }
    }
    return {.rows = std::move(rows_), .columns = std::move(columns)};
}

}

Counts counts_of(const Adjacency &graph, std::span<const Index> parent)
{
    Leaves leaves(parent);
    for (Index j = 0; j < graph.size(); ++j)
    {
        leaves.visit(j, graph.neighbours(j));
        leaves.finish(j);
    }
    return std::move(leaves).counts();
}

}
