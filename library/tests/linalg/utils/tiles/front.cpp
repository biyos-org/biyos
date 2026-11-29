#include "tiles/front.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/sparse/block.hpp"
#include "tiles/tiles.hpp"

#include <vector>

namespace biyos::test
{

namespace
{

using linalg::Block;
using linalg::Kernel;
using linalg::Tile;
using linalg::tile_of;

Block copy_of(Tile<const Real> tile)
{
    Block block(tile.rows(), tile.columns());
    for (Index j = 0; j < tile.columns(); ++j)
    {
        for (Index i = 0; i < tile.rows(); ++i)
        {
            block.at(i, j) = tile.at(i, j);
        }
    }
    return block;
}

Pivots pivot_at(Tile<Real> a, Index k, Index size)
{
    Pivots pivot{.main = {a.at(k, k)}, .below = {0.0}, .sizes = {size}};
    if (size == 2)
    {
        pivot.main.push_back(a.at(k + 1, k + 1));
        pivot.below = {a.at(k + 1, k), 0.0};
        a.at(k + 1, k) = 0.0;
    }
    return pivot;
}

void append(Pivots &found, const Pivots &pivot)
{
    found.main.insert(found.main.end(), pivot.main.begin(), pivot.main.end());
    found.below.insert(found.below.end(), pivot.below.begin(), pivot.below.end());
    found.sizes.insert(found.sizes.end(), pivot.sizes.begin(), pivot.sizes.end());
}

}

Block packed_of(Engine &engine, const Pivots &pivots, Index n)
{
    Block packed = drawn(engine, {n, n});
    const Tile<Real> tile = inside(packed);
    Index k = 0;
    for (const Index size : pivots.sizes)
    {
        tile.at(k, k) = pivots.main[to_size(k)];
        if (size == 2)
        {
            tile.at(k + 1, k + 1) = pivots.main[to_size(k + 1)];
            tile.at(k + 1, k) = 0.0;
        }
        k += size;
    }
    return packed;
}

Pivots eliminate(Kernel &kernel, Tile<Real> a, const std::vector<Index> &sizes)
{
    const Index n = a.rows();
    const Index p = order_of(sizes);
    Pivots found;
    Index k = 0;
    for (const Index size : sizes)
    {
        const Index rest = n - k - size;
        const Index inner = p - k - size;
        const Pivots pivot = pivot_at(a, k, size);
        const Tile<Real> panel = a.part(k + size, k, {rest, size});
        const Block w = copy_of(panel);
        kernel.divide_rows(panel, pivot.view());
        kernel.schur(a.part(k + size, k + size, {rest, inner}),
                     panel,
                     tile_of(w).part(0, 0, {inner, size}));
        kernel.schur(a.part(p, p, {n - p, n - p}),
                     panel.part(inner, 0, {n - p, size}),
                     tile_of(w).part(inner, 0, {n - p, size}));
        append(found, pivot);
        k += size;
    }
    return found;
}

}
