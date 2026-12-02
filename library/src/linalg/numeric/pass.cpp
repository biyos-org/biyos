#include "linalg/numeric/pass.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/entries.hpp"
#include "linalg/numeric/stack.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/numeric/tally.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"

#include <cstddef>
#include <span>

namespace biyos::linalg::numeric
{

namespace
{

Index contribution_of(const Panel &panel) noexcept
{
    return panel.front - panel.count;
}

Index delayed_of(const Panel &panel) noexcept
{
    return panel.summed - panel.count;
}

}

void Scratch::reserve(Index front)
{
    map.assign(to_size(front), 0);
    signs.assign(to_size(front), 0);
}

Pass::Pass(const Plan &plan, const Input &input, const Tools &tools)
    : plan_(plan), input_(input), tools_(tools)
{
}

Outcome Pass::run(const Room &room)
{
    tools_.store.clear();
    tools_.stack.clear();
    Tally tally;
    const Index nodes = to_index(plan_.tree.nodes.size());
    for (Index node = 0; node < nodes; ++node)
    {
        const Frame frame = frame_of(node);
        const Room need = need_of(frame);
        if (!fits(need, room))
        {
            return {.fits = false, .need = need, .node = node, .tally = tally};
        }
        if (!eliminate(node, frame, tally))
        {
            break;
        }
    }
    return {.fits = true, .need = {}, .node = nodes, .tally = tally};
}

const symbolic::Node &Pass::node_at(Index node) const noexcept
{
    return plan_.tree.nodes[to_size(node)];
}

Pass::Frame Pass::frame_of(Index node) const noexcept
{
    Index delays = 0;
    for (const Index child : plan_.children.of(node))
    {
        delays += delayed_of(tools_.store.panel(child));
    }
    return {.front = node_at(node).front + delays,
            .summed = node_at(node).columns() + delays,
            .delays = delays};
}

Room Pass::need_of(const Frame &frame) const noexcept
{
    return {.values = tools_.store.values() + Offset{frame.front} * frame.summed,
            .rows = tools_.store.rows() + frame.front,
            .stack = tools_.stack.top() + Stack::size_of(frame.front),
            .front = frame.front};
}

Offset Pass::incoming(Index node) const noexcept
{
    Offset held = 0;
    for (const Index child : plan_.children.of(node))
    {
        held += Stack::size_of(contribution_of(tools_.store.panel(child)));
    }
    return held;
}

void Pass::gather(Index node, std::span<Index> variables) const
{
    const symbolic::Node &at = node_at(node);
    const std::span<const Index> order = plan_.tree.permutation.order();
    const std::span<const Index> rows = plan_.tree.fronts.rows(node);
    std::size_t q = 0;
    for (Index k = 0; k < at.columns(); ++k)
    {
        variables[q++] = order[to_size(rows[to_size(k)])];
    }
    for (const Index child : plan_.children.of(node))
    {
        const Panel &panel = tools_.store.panel(child);
        const std::span<const Index> held = tools_.store.rows(child);
        for (Index k = panel.count; k < panel.summed; ++k)
        {
            variables[q++] = held[to_size(k)];
        }
    }
    for (Index k = at.columns(); k < at.front; ++k)
    {
        variables[q++] = order[to_size(rows[to_size(k)])];
    }
}

void Pass::assemble(Index node,
                    const Frame &frame,
                    std::span<const Index> variables,
                    Tile<Real> front) const
{
    const Index columns = node_at(node).columns();
    for (const Entry &entry : plan_.entries.of(node))
    {
        const Index row = entry.row < columns ? entry.row : entry.row + frame.delays;
        const Real scale = input_.scale[to_size(variables[to_size(row)])] *
                           input_.scale[to_size(variables[to_size(entry.column)])];
        front.at(row, entry.column) = scale * input_.values[to_size(entry.source)];
    }
}

void Pass::extend(Index node, const Frame &frame, Offset base, Tile<Real> front)
{
    const Index columns = node_at(node).columns();
    Index offset = columns;
    Offset at = base;
    for (const Index child : plan_.children.of(node))
    {
        const Panel &panel = tools_.store.panel(child);
        const Index delayed = delayed_of(panel);
        const Index size = contribution_of(panel);
        const std::span<const Index> below = plan_.tree.fronts.map(child);
        const std::span<Index> map = std::span(tools_.scratch.map).first(to_size(size));
        for (Index q = 0; q < delayed; ++q)
        {
            map[to_size(q)] = offset + q;
        }
        for (Index q = delayed; q < size; ++q)
        {
            const Index m = below[to_size(q - delayed)];
            map[to_size(q)] = m < columns ? m : m + frame.delays;
        }
        tools_.kernel.extend_add(tools_.stack.block(at, size), map, front);
        offset += delayed;
        at += Stack::size_of(size);
    }
}

Signs Pass::signs_of(std::span<const Index> variables, Index summed)
{
    if (input_.signs.empty())
    {
        return {};
    }
    const std::span<signed char> signs = std::span(tools_.scratch.signs).first(to_size(summed));
    for (std::size_t q = 0; q < signs.size(); ++q)
    {
        signs[q] = input_.signs[to_size(variables[q])];
    }
    return signs;
}

bool Pass::eliminate(Index node, const Frame &frame, Tally &tally)
{
    const Offset base = tools_.stack.top() - incoming(node);
    const std::span<Index> variables = tools_.store.open(node, frame.front, frame.summed);
    gather(node, variables);
    const Tile<Real> front = tools_.stack.open(frame.front);
    assemble(node, frame, variables, front);
    extend(node, frame, base, front);
    const Elimination elimination =
        tools_.pivoting.eliminate(tools_.kernel,
                                  {.values = front, .summed = frame.summed},
                                  signs_of(variables, frame.summed),
                                  input_.settings);
    const bool root = node_at(node).parent == symbolic::kRoot;
    const bool left = elimination.count < frame.summed;
    tally.add(elimination, frame.summed - elimination.count);
    if (elimination.claim == Report::Claim::None || (root && left))
    {
        tally.refuse();
        return false;
    }
    tools_.store.keep(node, elimination, front);
    const Index size = frame.front - elimination.count;
    tools_.stack.settle(base, front.part(elimination.count, elimination.count, {size, size}));
    return true;
}

}
