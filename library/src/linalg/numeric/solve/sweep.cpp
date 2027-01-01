#include "linalg/numeric/solve/sweep.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/solve/cut.hpp"
#include "linalg/numeric/solve/work.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/symbolic/forest.hpp"

#include <algorithm>
#include <ranges>

namespace biyos::linalg::numeric
{

namespace
{

void clear(Tile<Real> sums, Rows rows)
{
    for (Index c = 0; c < sums.columns(); ++c)
    {
        for (const Index row : rows)
        {
            sums.at(row, c) = 0.0;
        }
    }
}

void take(Tile<const Real> block, Rows pivots, Tile<Real> sums, Tile<Real> top)
{
    for (Index c = 0; c < top.columns(); ++c)
    {
        for (Index j = 0; j < top.rows(); ++j)
        {
            const Index pivot = pivots[to_size(j)];
            top.at(j, c) += block.at(pivot, c);
            sums.at(pivot, c) = 0.0;
        }
    }
}

}

Sweep::Sweep(const Factors &factors, Kernel &kernel, Work &work)
    : factors_(factors), kernel_(kernel), work_(work)
{
}

void Sweep::run(Tile<Real> block, const Passes &passes, const Timing &timing)
{
    if (passes.lower)
    {
        const Timer timer(timing.stream, timing.tree, "linalg", "forward");
        const Tile<Real> sums = work_.sums(block.columns());
        for (Index c = 0; c < sums.columns(); ++c)
        {
            std::ranges::fill(sums.column(c), 0.0);
        }
        for (Index part = 0; part < factors_.cut.parts(); ++part)
        {
            forward(part, block);
        }
    }
    if (passes.upper)
    {
        const Timer timer(timing.stream, timing.tree, "linalg", "backward");
        for (Index part = factors_.cut.parts(); part-- > 0;)
        {
            backward(part, block, passes);
        }
    }
    else if (passes.diagonal)
    {
        const Timer timer(timing.stream, timing.tree, "linalg", "divide");
        divide(block);
    }
}

void Sweep::forward(Index part, Tile<Real> block)
{
    const Tile<Real> sums = work_.sums(block.columns());
    for (const Index node : factors_.cut.nodes(part))
    {
        receive(node, sums);
        eliminate(node, block, sums);
    }
    hold(part, sums);
}

void Sweep::backward(Index part, Tile<Real> block, const Passes &passes)
{
    for (const Index node : factors_.cut.nodes(part) | std::views::reverse)
    {
        substitute(node, block, passes);
    }
}

void Sweep::receive(Index node, Tile<Real> sums)
{
    for (const Index part : factors_.cut.below(node))
    {
        const Tile<const Real> held = work_.held(part, sums.columns());
        kernel_.scatter_add(held, factors_.store.rows(node), sums);
    }
}

void Sweep::eliminate(Index node, Tile<Real> block, Tile<Real> sums)
{
    const Panel &panel = factors_.store.panel(node);
    if (panel.count == 0)
    {
        return;
    }
    const Index width = block.columns();
    const Rows rows = factors_.store.rows(node);
    const Rows pivots = rows.first(to_size(panel.count));
    const Rows rest = rows.subspan(to_size(panel.count));
    const Tile<Real> front = work_.front(panel.front, width);
    const Tile<Real> top = front.part(0, 0, {panel.count, width});
    const Tile<Real> low = front.part(panel.count, 0, {panel.contribution(), width});
    kernel_.gather(sums, rows, front);
    take(block, pivots, sums, top);
    kernel_.forward(factors_.store.factor(node), front);
    kernel_.scatter(top, pivots, block);
    kernel_.scatter(low, rest, sums);
}

void Sweep::hold(Index part, Tile<Real> sums)
{
    const Index above = factors_.cut.above(part);
    if (above == symbolic::kRoot)
    {
        return;
    }
    const Rows rows = factors_.store.rows(above);
    kernel_.gather(sums, rows, work_.held(part, sums.columns()));
    clear(sums, rows);
}

void Sweep::substitute(Index node, Tile<Real> block, const Passes &passes)
{
    const Panel &panel = factors_.store.panel(node);
    if (panel.count == 0)
    {
        return;
    }
    const Rows rows = factors_.store.rows(node);
    const Index width = block.columns();
    const Tile<Real> front = work_.front(panel.front, width);
    const Tile<Real> top = front.part(0, 0, {panel.count, width});
    kernel_.gather(block, rows, front);
    if (passes.diagonal)
    {
        divide(node, top);
    }
    kernel_.backward(factors_.store.factor(node), front);
    kernel_.scatter(top, rows.first(to_size(panel.count)), block);
}

void Sweep::divide(Index node, Tile<Real> pivots)
{
    kernel_.divide_columns(pivots, factors_.store.diagonal(node));
}

void Sweep::divide(Tile<Real> block)
{
    for (Index node = 0; node < factors_.store.nodes(); ++node)
    {
        const Index count = factors_.store.panel(node).count;
        const Rows rows = factors_.store.rows(node).first(to_size(count));
        const Tile<Real> pivots = work_.front(count, block.columns());
        kernel_.gather(block, rows, pivots);
        divide(node, pivots);
        kernel_.scatter(pivots, rows, block);
    }
}

}
