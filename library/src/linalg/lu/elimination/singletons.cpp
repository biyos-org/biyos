#include "linalg/lu/elimination/singletons.hpp"

#include "linalg/lu/elimination/active.hpp"

#include <algorithm>
#include <functional>

namespace biyos::linalg::lu
{

namespace
{

void enqueue(Elimination &elimination, Singleton singleton)
{
    elimination.queue.push_back(singleton);
    std::ranges::push_heap(elimination.queue, std::greater{});
}

Singleton dequeue(Elimination &elimination) noexcept
{
    std::ranges::pop_heap(elimination.queue, std::greater{});
    const Singleton singleton = elimination.queue.back();
    elimination.queue.pop_back();
    return singleton;
}

bool singleton_column(const Elimination &elimination, Index position) noexcept
{
    const Active &active = elimination.active;
    const bool open = active.states.positions[to_size(position)] == State::Active;
    return open && active.columns.length(position) == 1;
}

bool singleton_row(const Elimination &elimination, Index row) noexcept
{
    const Active &active = elimination.active;
    const bool open = active.states.rows[to_size(row)] == State::Active;
    return open && active.rows.length(row) == 1;
}

void enqueue_column(Elimination &elimination, Index position)
{
    if (singleton_column(elimination, position))
    {
        const Index row = elimination.active.columns.at<Link>(position).front().index;
        enqueue(elimination, Singleton{.row = row, .position = position});
    }
}

void enqueue_row(Elimination &elimination, Index row)
{
    if (singleton_row(elimination, row))
    {
        const Index position = elimination.active.rows.at<Link>(row).front().index;
        enqueue(elimination, Singleton{.row = row, .position = position});
    }
}

Room pivot_column(Elimination &elimination, Singleton singleton)
{
    if (!singleton_column(elimination, singleton.position))
    {
        return Room::Enough;
    }
    const Index step = steps_of(elimination);
    const Room room = pivot(elimination, singleton.row, singleton.position);
    if (room == Room::Enough)
    {
        for (const Index j : indices_of(elimination.factors.upper, step))
        {
            enqueue_column(elimination, j);
        }
    }
    return room;
}

bool usable(const Elimination &elimination, Singleton singleton) noexcept
{
    if (!singleton_row(elimination, singleton.row))
    {
        return false;
    }
    const Active &active = elimination.active;
    const Link link = active.rows.at<Link>(singleton.row).front();
    return active.above_floor(link.index, active.value_at(link.index, link.slot));
}

Room pivot_row(Elimination &elimination, Singleton singleton)
{
    if (!usable(elimination, singleton))
    {
        return Room::Enough;
    }
    const Index step = steps_of(elimination);
    const Room room = pivot(elimination, singleton.row, singleton.position);
    if (room == Room::Enough)
    {
        for (const Index i : indices_of(elimination.factors.lower, step))
        {
            enqueue_row(elimination, i);
        }
    }
    return room;
}

}

Room singleton_columns(Elimination &elimination)
{
    elimination.queue.clear();
    const Buckets &columns = elimination.lists.columns;
    for (Index j = columns.head(1); j != kNone; j = columns.next(j))
    {
        enqueue_column(elimination, j);
    }
    while (!elimination.queue.empty())
    {
        const Room room = pivot_column(elimination, dequeue(elimination));
        if (room == Room::Short)
        {
            return room;
        }
    }
    return Room::Enough;
}

Room singleton_rows(Elimination &elimination)
{
    elimination.queue.clear();
    const Buckets &rows = elimination.lists.rows;
    for (Index i = rows.head(1); i != kNone; i = rows.next(i))
    {
        enqueue_row(elimination, i);
    }
    while (!elimination.queue.empty())
    {
        const Room room = pivot_row(elimination, dequeue(elimination));
        if (room == Room::Short)
        {
            return room;
        }
    }
    return Room::Enough;
}

}
