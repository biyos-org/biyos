#include "graphs.hpp"

#include "core/numbers.hpp"
#include "draws.hpp"
#include "entries.hpp"
#include "linalg/quotient/graph.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

using linalg::Pattern;
using linalg::Permutation;

class Dense
{
  public:
    explicit Dense(Index size) : size_(size), cells_(to_size(size) * to_size(size), false) {}

    void set(Index i, Index j) { cells_[place(i, j)] = true; }
    bool has(Index i, Index j) const { return cells_[place(i, j)]; }

  private:
    std::size_t place(Index i, Index j) const
    {
        return to_size((std::max)(i, j)) * to_size(size_) + to_size((std::min)(i, j));
    }

    Index size_;
    std::vector<bool> cells_;
};

Dense permuted(const Pattern &pattern, const Permutation &permutation)
{
    const std::span<const Index> inverse = permutation.inverse();
    Dense dense(pattern.size());
    for (Index j = 0; j < pattern.size(); ++j)
    {
        for (const Index i : pattern.column(j))
        {
            dense.set(inverse[to_size(i)], inverse[to_size(j)]);
        }
    }
    return dense;
}

std::vector<Index> rows_below(const Dense &dense, Index size, Index k)
{
    std::vector<Index> rows;
    for (Index i = k + 1; i < size; ++i)
    {
        if (dense.has(i, k))
        {
            rows.push_back(i);
        }
    }
    return rows;
}

void connect(Dense &dense, std::span<const Index> rows)
{
    for (const Index i : rows)
    {
        for (const Index j : rows)
        {
            dense.set(i, j);
        }
    }
}

}

Pattern linked(Index size, std::span<const Link> links)
{
    std::vector<Entry> entries;
    for (Index i = 0; i < size; ++i)
    {
        entries.push_back({.row = i, .column = i, .value = 1.0});
    }
    for (const Link &link : links)
    {
        const Index row = (std::max)(link.row, link.column);
        const Index column = (std::min)(link.row, link.column);
        entries.push_back({.row = row, .column = column, .value = 1.0});
    }
    return assemble(size, std::move(entries)).pattern();
}

Pattern grid(Index side)
{
    std::vector<Link> links;
    for (Index r = 0; r < side; ++r)
    {
        for (Index c = 0; c < side; ++c)
        {
            const Index node = r * side + c;
            if (c + 1 < side)
            {
                links.push_back({.row = node + 1, .column = node});
            }
            if (r + 1 < side)
            {
                links.push_back({.row = node + side, .column = node});
            }
        }
    }
    return linked(side * side, links);
}

Pattern arrow(Index size)
{
    std::vector<Link> links;
    for (Index i = 1; i < size; ++i)
    {
        links.push_back({.row = i, .column = 0});
    }
    return linked(size, links);
}

Pattern diagonal(Index size)
{
    return linked(size, {});
}

Pattern scattered(std::uint64_t seed, Index size, Index links)
{
    Engine engine(seed);
    std::vector<Link> drawn;
    for (Index k = 0; k < links; ++k)
    {
        const Index row = below(engine, size);
        const Index column = below(engine, size);
        if (row != column)
        {
            drawn.push_back({.row = row, .column = column});
        }
    }
    return linked(size, drawn);
}

std::vector<std::vector<Index>> factored(const Pattern &pattern, const Permutation &permutation)
{
    const Index n = pattern.size();
    Dense dense = permuted(pattern, permutation);
    std::vector<std::vector<Index>> below;
    for (Index k = 0; k < n; ++k)
    {
        below.push_back(rows_below(dense, n, k));
        connect(dense, below.back());
    }
    return below;
}

Offset filled(const Pattern &pattern, const Permutation &permutation)
{
    Offset entries = 0;
    for (const std::vector<Index> &rows : factored(pattern, permutation))
    {
        entries += 1 + to_offset(rows.size());
    }
    return entries;
}

linalg::quotient::Graph loaded(const Pattern &pattern, Index dense)
{
    linalg::quotient::Graph graph;
    graph.prepare(pattern.size(), pattern.entries());
    graph.load(pattern, dense);
    return graph;
}

}
