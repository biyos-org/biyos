#include "linalg/numeric/solve/sweep.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/solve/work.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace biyos::linalg::numeric
{

namespace
{

Index pivots_of(std::span<const Index> sizes, Index count)
{
    Index covered = 0;
    Index pivots = 0;
    while (covered < count)
    {
        covered += sizes[to_size(pivots)];
        ++pivots;
    }
    return pivots;
}

}

Sweep::Sweep(const Factors &factors, Kernel &kernel, Work &work)
    : factors_(factors), kernel_(kernel), work_(work)
{
}

void Sweep::forward(Tile<Real> block, const Timing &timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "forward");
    const Store &store = factors_.store;
    const Index width = block.columns();
    Offset top = 0;
    for (Index node = 0; node < store.nodes(); ++node)
    {
        const Panel &panel = store.panel(node);
        const std::span<const Index> rows = store.rows(node);
        const Offset base = top - incoming(node, width);
        place(rows);
        const Tile<Real> front = work_.front(panel.front, width);
        load(node, block, front);
        gather(node, base, front);
        kernel_.forward(store.factor(node), front);
        kernel_.scatter(front.part(0, 0, {panel.count, width}),
                        rows.first(to_size(panel.count)),
                        block);
        top = push(base, front.part(panel.count, 0, {panel.contribution(), width}));
    }
}

void Sweep::divide(Tile<Real> block, const Timing &timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "divide");
    const Store &store = factors_.store;
    const Diagonal d = store.diagonal();
    Index pivot = 0;
    for (Index node = 0; node < store.nodes(); ++node)
    {
        const Panel &panel = store.panel(node);
        const std::span<const Index> rows = store.rows(node).first(to_size(panel.count));
        const std::span<const Index> rest = d.sizes.subspan(to_size(pivot));
        const Index pivots = pivots_of(rest, panel.count);
        const Diagonal part{.main = d.main.subspan(to_size(panel.position), to_size(panel.count)),
                            .below = d.below.subspan(to_size(panel.position), to_size(panel.count)),
                            .sizes = rest.first(to_size(pivots))};
        const Tile<Real> front = work_.front(panel.count, block.columns());
        kernel_.gather(block, rows, front);
        kernel_.divide_columns(front, part);
        kernel_.scatter(front, rows, block);
        pivot += pivots;
    }
}

void Sweep::backward(Tile<Real> block, const Timing &timing)
{
    const Timer timer(timing.stream, timing.tree, "linalg", "backward");
    const Store &store = factors_.store;
    for (Index node = store.nodes(); node-- > 0;)
    {
        const Panel &panel = store.panel(node);
        const std::span<const Index> rows = store.rows(node);
        const Tile<Real> front = work_.front(panel.front, block.columns());
        kernel_.gather(block, rows, front);
        kernel_.backward(store.factor(node), front);
        kernel_.scatter(front.part(0, 0, {panel.count, block.columns()}),
                        rows.first(to_size(panel.count)),
                        block);
    }
}

void Sweep::place(std::span<const Index> rows)
{
    const std::span<Index> position = work_.position();
    for (std::size_t k = 0; k < rows.size(); ++k)
    {
        position[to_size(rows[k])] = to_index(k);
    }
}

void Sweep::load(Index node, Tile<const Real> block, Tile<Real> front)
{
    const symbolic::Node &at = factors_.tree.nodes[to_size(node)];
    const std::span<const Index> order = factors_.tree.permutation.order();
    const std::span<const Index> rows = factors_.tree.fronts.rows(node);
    const std::span<const Index> position = work_.position();
    for (Index k = 0; k < at.columns(); ++k)
    {
        const Index variable = order[to_size(rows[to_size(k)])];
        const Index local = position[to_size(variable)];
        for (Index c = 0; c < block.columns(); ++c)
        {
            front.at(local, c) = block.at(variable, c);
        }
    }
}

Offset Sweep::incoming(Index node, Index width) const
{
    Offset held = 0;
    for (const Index child : factors_.children.of(node))
    {
        held += Offset{factors_.store.panel(child).contribution()} * width;
    }
    return held;
}

void Sweep::gather(Index node, Offset base, Tile<Real> front)
{
    const Index width = front.columns();
    const std::span<const Index> position = work_.position();
    Offset at = base;
    for (const Index child : factors_.children.of(node))
    {
        const Panel &panel = factors_.store.panel(child);
        const Index size = panel.contribution();
        const std::span<const Index> rows =
            factors_.store.rows(child).subspan(to_size(panel.count));
        const std::span<Index> map = work_.map(size);
        for (Index q = 0; q < size; ++q)
        {
            map[to_size(q)] = position[to_size(rows[to_size(q)])];
        }
        kernel_.scatter_add(work_.held(at, size, width), map, front);
        at += Offset{size} * width;
    }
}

Offset Sweep::push(Offset base, Tile<const Real> contribution)
{
    const Tile<Real> held = work_.held(base, contribution.rows(), contribution.columns());
    for (Index c = 0; c < contribution.columns(); ++c)
    {
        std::ranges::copy(contribution.column(c), held.column(c).begin());
    }
    return base + Offset{contribution.rows()} * contribution.columns();
}

}
