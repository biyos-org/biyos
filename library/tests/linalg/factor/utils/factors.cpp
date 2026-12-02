#include "factors.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/sparse/block.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace biyos::test
{

namespace
{

using linalg::Block;
using linalg::Diagonal;
using linalg::Tile;
using linalg::numeric::Panel;
using linalg::numeric::Store;

std::vector<Index> positions_of(std::span<const Index> order)
{
    std::vector<Index> position(order.size());
    for (std::size_t p = 0; p < order.size(); ++p)
    {
        position[to_size(order[p])] = static_cast<Index>(p);
    }
    return position;
}

void add_panel(Block &l, const Store &store, Index node, std::span<const Index> position)
{
    const Panel &panel = store.panel(node);
    const Tile<const Real> factor = store.factor(node);
    const std::span<const Index> rows = store.rows(node);
    for (Index k = 0; k < panel.count; ++k)
    {
        const Index column = panel.position + k;
        l.at(column, column) = 1.0;
        for (Index i = k + 1; i < panel.front; ++i)
        {
            l.at(position[to_size(rows[to_size(i)])], column) = factor.at(i, k);
        }
    }
}

Block lower_of(const Store &store, std::span<const Index> position)
{
    const Index n = static_cast<Index>(position.size());
    Block l(n, n);
    for (Index node = 0; node < store.nodes(); ++node)
    {
        add_panel(l, store, node, position);
    }
    return l;
}

Block diagonal_of(const Diagonal &d, Index n)
{
    Block block(n, n);
    Index k = 0;
    for (const Index size : d.sizes)
    {
        block.at(k, k) = d.main[to_size(k)];
        if (size == 2)
        {
            block.at(k + 1, k + 1) = d.main[to_size(k + 1)];
            block.at(k + 1, k) = d.below[to_size(k)];
            block.at(k, k + 1) = d.below[to_size(k)];
        }
        k += size;
    }
    return block;
}

Real product(const Block &l, const Block &d, Index i, Index j)
{
    Real sum = 0.0;
    for (Index a = 0; a < d.rows(); ++a)
    {
        for (Index b = (std::max)(a - 1, Index{0}); b < (std::min)(a + 2, d.columns()); ++b)
        {
            sum += l.at(i, a) * d.at(a, b) * l.at(j, b);
        }
    }
    return sum;
}

void add_bits(std::vector<std::uint64_t> &bits, std::span<const Real> values)
{
    for (const Real value : values)
    {
        bits.push_back(std::bit_cast<std::uint64_t>(value));
    }
}

void add_factor(std::vector<std::uint64_t> &bits, const Store &store, Index node)
{
    const Panel &panel = store.panel(node);
    const Tile<const Real> factor = store.factor(node);
    for (Index k = 0; k < panel.count; ++k)
    {
        for (Index i = k + 1; i < panel.front; ++i)
        {
            bits.push_back(std::bit_cast<std::uint64_t>(factor.at(i, k)));
        }
    }
}

}

Block restored(const Store &store)
{
    const std::span<const Index> order = store.order();
    const std::vector<Index> position = positions_of(order);
    const Block l = lower_of(store, position);
    const Block d = diagonal_of(store.diagonal(), static_cast<Index>(order.size()));
    const Index n = static_cast<Index>(order.size());
    Block result(n, n);
    for (Index q = 0; q < n; ++q)
    {
        for (Index p = 0; p < n; ++p)
        {
            result.at(order[to_size(p)], order[to_size(q)]) = product(l, d, p, q);
        }
    }
    return result;
}

std::vector<std::uint64_t> stored_bits(const Store &store)
{
    const Diagonal d = store.diagonal();
    std::vector<std::uint64_t> bits;
    add_bits(bits, d.main);
    add_bits(bits, d.below);
    for (Index node = 0; node < store.nodes(); ++node)
    {
        add_factor(bits, store, node);
    }
    return bits;
}

std::vector<Index> stored_indices(const Store &store)
{
    const Diagonal d = store.diagonal();
    std::vector<Index> indices(store.order().begin(), store.order().end());
    indices.insert(indices.end(), d.sizes.begin(), d.sizes.end());
    for (Index node = 0; node < store.nodes(); ++node)
    {
        const Panel &panel = store.panel(node);
        indices.push_back(panel.position);
        indices.push_back(panel.count);
        const std::span<const Index> rows = store.rows(node);
        indices.insert(indices.end(), rows.begin(), rows.end());
    }
    return indices;
}

Block scaled(const Block &dense, std::span<const Real> scale)
{
    Block result(dense.rows(), dense.columns());
    for (Index j = 0; j < dense.columns(); ++j)
    {
        for (Index i = 0; i < dense.rows(); ++i)
        {
            result.at(i, j) = scale[to_size(i)] * dense.at(i, j) * scale[to_size(j)];
        }
    }
    return result;
}

}
