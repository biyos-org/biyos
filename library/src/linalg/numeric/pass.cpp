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
#include "linalg/product/absorb.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/merge.hpp"
#include "linalg/symbolic/sources.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

namespace
{

Index delayed_of(const Panel &panel) noexcept
{
    return panel.summed - panel.count;
}

Shape widened(const Shape &shape, Index delays) noexcept
{
    return {.rows = shape.rows + delays, .columns = shape.columns + delays};
}

symbolic::Grown opened_of(const Panel &panel) noexcept
{
    return {.columns = panel.summed, .front = panel.front, .closed = false};
}

symbolic::Grown closed_of(const Panel &panel) noexcept
{
    return {.columns = panel.count, .front = panel.front, .closed = true};
}

}

void Scratch::reserve(Index front, Index size)
{
    map.assign(to_size(front), 0);
    signs.assign(to_size(front), 0);
    references.assign(to_size(front), 0.0);
    places.assign(to_size(size), 0);
    batch.reserve(to_size(front));
}

Index Pass::Frame::place(Index row) const noexcept
{
    return row < summed - delays ? row : row + delays;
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
    Index task = 0;
    for (const Index node : nodes)
    {
        if (halted())
        {
            tally.refuse();
            return outcome(State::Halted, {}, tally);
        }
        task = join(task, node);
        const Frame frame = frame_of(node);
        charge(node, frame);
        if (spent())
        {
            tally.refuse();
            return outcome(State::Spent, {}, tally);
        }
        const Room need = need_of(frame);
        if (!fits(need, room))
        {
            return outcome(State::Short, need, tally);
        }
        if (!eliminate(node, frame, tally))
        {
            return outcome(State::Fitted, {}, tally);
        }
    }
    join(task, last);
    if (!hold())
    {
        return outcome(State::Short, held_need(), tally);
    }
    return outcome(State::Fitted, {}, tally);
}

bool Pass::halted() const
{
    return plan_.deadline != nullptr && plan_.deadline->reached();
}

void Pass::charge(Index node, const Frame &frame) noexcept
{
    const symbolic::Costs &costs = plan_.tree.costs;
    symbolic::Load replaced;
    if (frame.delays > 0)
    {
        const symbolic::Grown opened{.columns = frame.summed,
                                     .front = frame.opened.rows,
                                     .closed = false};
        replaced.add(load_of(node_at(node), costs));
        growth_.add(load_of(node_at(node), opened, costs));
    }
    for (const Index child : plan_.children.of(node))
    {
        const Panel &panel = tools_.store.panel(child);
        const symbolic::Node &planned = node_at(child);
        const bool received = panel.front > planned.front;
        const bool passed = delayed_of(panel) > 0;
        if (received || passed)
        {
            replaced.add(load_of(planned, opened_of(panel), costs));
            growth_.add(load_of(planned, closed_of(panel), costs));
        }
    }
    growth_.remove(replaced);
}

bool Pass::spent() const noexcept
{
    return growth_.total(plan_.quota.sides) > plan_.quota.growth;
}

Outcome Pass::outcome(State state, const Room &need, const Tally &tally) const noexcept
{
    return {.state = state, .need = need, .peak = stack_.peak(), .growth = growth_, .tally = tally};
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
    return {.opened = widened(node_at(node).opened(), delays),
            .summed = node_at(node).columns() + delays,
            .delays = delays};
}

Room Pass::need_of(const Frame &frame) const noexcept
{
    const Usage usage = tools_.store.usage(shelf_);
    return {.values = usage.values + Offset{frame.opened.rows} * frame.summed,
            .rows = usage.rows + frame.opened.rows,
            .stack = stack_.top() + area_of(frame.opened),
            .held = 0,
            .front = frame.opened.rows};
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

bool Pass::hold()
{
    return tools_.held[to_size(shelf_)].take(stack_);
}

Shape Pass::shape_of(Index node) const noexcept
{
    return widened(node_at(node).block(), delayed_of(tools_.store.panel(node)));
}

Offset Pass::incoming(Index node) const noexcept
{
    Offset held = 0;
    for (const Index child : plan_.children.of(node))
    {
        if (owns(child))
        {
            held += area_of(shape_of(child));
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
    for (const Entry &entry : plan_.entries.of(node))
    {
        const Index row = frame.place(entry.row);
        const Real scale = input_.scale[to_size(variables[to_size(row)])] *
                           input_.scale[to_size(variables[to_size(entry.column)])];
        front.at(row, entry.column) = scale * input_.values[to_size(entry.source)];
    }
}

std::span<const Index> Pass::map_of(Index child, const Frame &frame, Index offset) const
{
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
        map[to_size(q)] = frame.place(below[to_size(q - delayed)]);
    }
    return map;
}

Tile<const Real> Pass::block_of(Index child, Cursor &cursor) const
{
    const Shape shape = shape_of(child);
    const Offset length = area_of(shape);
    const Index owner = plan_.split.owner(child);
    if (owner == shelf_)
    {
        const Offset at = cursor.at;
        cursor.at += length;
        return stack_.block(at, shape);
    }
    const Offset away = owner == cursor.owner ? cursor.away : 0;
    cursor.away = away + length;
    cursor.owner = owner;
    return tools_.held[to_size(owner)].block(away, shape);
}

void Pass::extend(Index node, const Frame &frame, Offset base, Tile<Real> front)
{
    Index offset = node_at(node).columns();
    Cursor cursor{.at = base, .away = 0, .owner = shelf_};
    for (const Index child : plan_.children.of(node))
    {
        const Tile<const Real> block = block_of(child, cursor);
        if (block.columns() > 0)
        {
            tools_.kernel.extend_add(block, map_of(child, frame, offset), front);
        }
        offset += delayed_of(tools_.store.panel(child));
    }
}

std::span<const Index> Pass::places_of(Index node, const Frame &frame) const
{
    const std::span<const Index> rows = plan_.tree.fronts.rows(node);
    const std::span<Index> places = tools_.scratch.places;
    for (std::size_t q = 0; q < rows.size(); ++q)
    {
        places[to_size(rows[q])] = frame.place(to_index(q));
    }
    return places;
}

Factored Pass::factored_of(const symbolic::Source &source) const
{
    const Panel &panel = tools_.store.panel(source.node);
    const Index from = source.from + panel.front - node_at(source.node).front;
    const Tile<const Real> l = tools_.store.factor(source.node);
    return {.l = l.part(from, 0, {panel.front - from, panel.count}),
            .d = tools_.store.diagonal(source.node),
            .rows = plan_.tree.fronts.rows(source.node).subspan(to_size(source.from))};
}

void Pass::absorb(Index node, const Frame &frame, Tile<Real> front)
{
    const std::span<const symbolic::Source> sources = plan_.tree.sources.of(node);
    if (sources.empty())
    {
        return;
    }
    const std::span<const Index> places = places_of(node, frame);
    std::vector<Factored> &batch = tools_.scratch.batch;
    batch.clear();
    for (const symbolic::Source &source : sources)
    {
        if (batch.size() == batch.capacity())
        {
            tools_.kernel.absorb(front, batch, places);
            batch.clear();
        }
        batch.push_back(factored_of(source));
    }
    tools_.kernel.absorb(front, batch, places);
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
    const std::span<Index> variables =
        tools_.store.open(shelf_, node, frame.opened.rows, frame.summed);
    gather(node, variables);
    const Tile<Real> front = stack_.open(frame.opened);
    assemble(node, frame, variables, front);
    extend(node, frame, base, front);
    absorb(node, frame, front);
    const Front columns{.values = front,
                        .summed = frame.summed,
                        .references = references_of(variables, frame.summed),
                        .delayed = frame.delays};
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
    stack_.settle(base, front.part(elimination.count, elimination.count, shape_of(node)));
    return true;
}

}
