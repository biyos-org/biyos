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

Index delayed_of(const Panel &panel) noexcept
{
    return panel.summed - panel.count;
}

}

void Scratch::reserve(Index front)
{
    map.assign(to_size(front), 0);
    signs.assign(to_size(front), 0);
    references.assign(to_size(front), 0.0);
}

Pass::Pass(const Plan &plan, const Input &input, const Tools &tools, Index shelf)
    : plan_(plan), input_(input), tools_(tools), shelf_(shelf), stack_(tools.stack)
{
}

Outcome Pass::run(const Room &room)
{
    tools_.store.clear(shelf_);
    stack_.clear();
    Tally tally;
    const std::span<const Index> nodes = plan_.split.shelf(shelf_);
    const Index last = to_index(plan_.tree.nodes.size());
    const Index end = to_index(nodes.size());
    Index task = 0;
    for (std::size_t k = 0; k < nodes.size(); ++k)
    {
        const Index node = nodes[k];
        task = join(task, node);
        const Frame frame = frame_of(node);
        const Room need = need_of(frame);
        if (!fits(need, room))
        {
            return {.fits = false,
                    .need = need,
                    .node = to_index(k),
                    .peak = stack_.peak(),
                    .tally = tally};
        }
        if (!eliminate(node, frame, tally))
        {
            return {.fits = true, .need = {}, .node = end, .peak = stack_.peak(), .tally = tally};
        }
    }
    join(task, last);
    if (!hold(room))
    {
        return {.fits = false,
                .need = held_need(),
                .node = end - 1,
                .peak = stack_.peak(),
                .tally = tally};
    }
    return {.fits = true, .need = {}, .node = end, .peak = stack_.peak(), .tally = tally};
}

Index Pass::join(Index task, Index node)
{
    if (shelf_ != plan_.split.top())
    {
        return task;
    }
    for (; task < plan_.split.tasks(); ++task)
    {
        const std::span<const Index> nodes = plan_.split.shelf(task);
        if (nodes.back() >= node)
        {
            break;
        }
        tools_.store.join(task, nodes);
    }
    return task;
}

bool Pass::owns(Index node) const noexcept
{
    return plan_.split.owner(node) == shelf_;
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
    const Usage usage = tools_.store.usage(shelf_);
    return {.values = usage.values + Offset{frame.front} * frame.summed,
            .rows = usage.rows + frame.front,
            .stack = stack_.top() + Stack::size_of(frame.front),
            .held = 0,
            .front = frame.front};
}

Room Pass::held_need() const noexcept
{
    const Usage usage = tools_.store.usage(shelf_);
    return {.values = usage.values,
            .rows = usage.rows,
            .stack = stack_.top(),
            .held = stack_.top(),
            .front = 0};
}

bool Pass::hold(const Room &room)
{
    if (stack_.top() > room.held)
    {
        return false;
    }
    tools_.held[to_size(shelf_)].copy(stack_);
    return true;
}

Offset Pass::incoming(Index node) const noexcept
{
    Offset held = 0;
    for (const Index child : plan_.children.of(node))
    {
        if (owns(child))
        {
            held += Stack::size_of(tools_.store.panel(child).contribution());
        }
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

std::span<const Index> Pass::map_of(Index node, Index child, const Frame &frame, Index offset) const
{
    const Index columns = node_at(node).columns();
    const Panel &panel = tools_.store.panel(child);
    const Index delayed = delayed_of(panel);
    const Index size = panel.contribution();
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
    return map;
}

Tile<const Real> Pass::block_of(Index child, Cursor &cursor) const
{
    const Index size = tools_.store.panel(child).contribution();
    const Offset length = Stack::size_of(size);
    const Index owner = plan_.split.owner(child);
    if (owner == shelf_)
    {
        const Offset at = cursor.at;
        cursor.at += length;
        return stack_.block(at, size);
    }
    const Offset away = owner == cursor.owner ? cursor.away : 0;
    cursor.away = away + length;
    cursor.owner = owner;
    return tools_.held[to_size(owner)].block(away, size);
}

void Pass::extend(Index node, const Frame &frame, Offset base, Tile<Real> front)
{
    Index offset = node_at(node).columns();
    Cursor cursor{.at = base, .away = 0, .owner = shelf_};
    for (const Index child : plan_.children.of(node))
    {
        const std::span<const Index> map = map_of(node, child, frame, offset);
        tools_.kernel.extend_add(block_of(child, cursor), map, front);
        offset += delayed_of(tools_.store.panel(child));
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

std::span<const Real> Pass::references_of(std::span<const Index> variables, Index summed)
{
    const std::span<Real> references = std::span(tools_.scratch.references).first(to_size(summed));
    for (std::size_t q = 0; q < references.size(); ++q)
    {
        references[q] = input_.references[to_size(variables[q])];
    }
    return references;
}

bool Pass::eliminate(Index node, const Frame &frame, Tally &tally)
{
    const Offset base = stack_.top() - incoming(node);
    const std::span<Index> variables = tools_.store.open(shelf_, node, frame.front, frame.summed);
    gather(node, variables);
    const Tile<Real> front = stack_.open(frame.front);
    assemble(node, frame, variables, front);
    extend(node, frame, base, front);
    const Front columns{.values = front,
                        .summed = frame.summed,
                        .references = references_of(variables, frame.summed)};
    const Elimination elimination = tools_.pivoting.eliminate(tools_.kernel,
                                                              columns,
                                                              signs_of(variables, frame.summed),
                                                              input_.settings);
    const bool root = node_at(node).parent == symbolic::kRoot;
    const bool left = elimination.count < frame.summed;
    tally.add(elimination, node_at(node).columns());
    if (elimination.claim == Report::Claim::None || (root && left))
    {
        tally.refuse();
        return false;
    }
    tools_.store.keep(node, elimination, front);
    const Index size = frame.front - elimination.count;
    stack_.settle(base, front.part(elimination.count, elimination.count, {size, size}));
    return true;
}

}
