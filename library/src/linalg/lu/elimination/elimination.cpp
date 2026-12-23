#include "linalg/lu/elimination/elimination.hpp"

#include "linalg/lu/elimination/schur.hpp"

#include <algorithm>
#include <span>

namespace biyos::linalg::lu
{

namespace
{

Offset grown(Offset capacity, Index size) noexcept
{
    return 2 * capacity + size;
}

bool fits(const Elimination &elimination, Index step, Index lower, Index upper) noexcept
{
    return fits(elimination.factors.lower, step, lower) &&
           fits(elimination.factors.upper, step, upper);
}

Index record(Elimination &elimination, Index row, Index position, Real value) noexcept
{
    Factors &factors = elimination.factors;
    const Index step = steps_of(elimination);
    factors.rows.push_back(row);
    factors.positions.push_back(position);
    factors.pivots.push_back(value);
    open(factors.lower, step);
    open(factors.upper, step);
    return step;
}

void eliminate_row(Elimination &elimination, Index step, Index row, Index position) noexcept
{
    Active &active = elimination.active;
    for (const Link link : active.rows.at<Link>(row))
    {
        if (link.index != position)
        {
            push(elimination.factors.upper, step, link.index, active.take(link.index, link.slot));
        }
    }
    active.rows.clear(row);
    active.states.rows[to_size(row)] = State::Pivoted;
    elimination.lists.rows.drop(row);
}

void eliminate_column(Elimination &elimination, Index step, Index row, Index position) noexcept
{
    Active &active = elimination.active;
    const Real pivot = elimination.factors.pivots[to_size(step)];
    const std::span<const Link> links = active.columns.at<Link>(position);
    const std::span<const Real> values = active.columns.at<Real>(position);
    for (std::size_t k = 0; k < links.size(); ++k)
    {
        if (links[k].index != row)
        {
            push(elimination.factors.lower, step, links[k].index, values[k] / pivot);
            active.unlink(links[k].index, links[k].slot);
        }
    }
    active.columns.clear(position);
    active.states.positions[to_size(position)] = State::Pivoted;
    elimination.lists.columns.drop(position);
}

void drop_rejected(Elimination &elimination) noexcept
{
    const std::vector<State> &states = elimination.active.states.positions;
    Triangle &upper = elimination.factors.upper;
    const std::size_t steps = upper.starts.size() - 1;
    Offset end = 0;
    for (std::size_t k = 0; k < steps; ++k)
    {
        const Offset first = upper.starts[k];
        upper.starts[k] = end;
        for (Offset e = first; e < upper.starts[k + 1]; ++e)
        {
            const std::size_t at = to_size(e);
            if (states[to_size(upper.indices[at])] != State::Rejected)
            {
                upper.indices[to_size(end)] = upper.indices[at];
                upper.values[to_size(end)] = upper.values[at];
                ++end;
            }
        }
    }
    upper.starts[steps] = end;
    upper.indices.resize(to_size(end));
    upper.values.resize(to_size(end));
}

void settle(Elimination &elimination, Index step) noexcept
{
    Active &active = elimination.active;
    for (const Index i : indices_of(elimination.factors.lower, step))
    {
        elimination.lists.rows.place(i, active.rows.length(i));
    }
    for (const Index j : indices_of(elimination.factors.upper, step))
    {
        if (active.viable(j))
        {
            elimination.lists.columns.place(j, active.columns.length(j));
        }
        else
        {
            reject(elimination, j);
        }
    }
}

}

void widen(Capacities &capacities, Offset entries, Index size) noexcept
{
    const Offset active = 2 * entries + size;
    const Offset factor = entries + size;
    capacities.columns = (std::max)(capacities.columns, active);
    capacities.rows = (std::max)(capacities.rows, active);
    capacities.lower = (std::max)(capacities.lower, factor);
    capacities.upper = (std::max)(capacities.upper, factor);
}

void grow(Capacities &capacities, Index size) noexcept
{
    capacities.columns = grown(capacities.columns, size);
    capacities.rows = grown(capacities.rows, size);
    capacities.lower = grown(capacities.lower, size);
    capacities.upper = grown(capacities.upper, size);
}

void reset(Elimination &elimination, Index size, const Capacities &capacities)
{
    elimination.active.reset(size, capacities.columns, capacities.rows);
    elimination.lists.columns.reset(size);
    elimination.lists.rows.reset(size);
    reset(elimination.factors, size, capacities.lower, capacities.upper);
    elimination.marks.assign(to_size(size), kNone);
    elimination.tails.assign(to_size(size), 0);
    elimination.counts.assign(to_size(size), 0);
    elimination.queue.clear();
    elimination.queue.reserve(to_size(size));
    elimination.scans = 0;
}

Index steps_of(const Elimination &elimination) noexcept
{
    return to_index(elimination.factors.pivots.size());
}

Room pivot(Elimination &elimination, Index row, Index position)
{
    const Active &active = elimination.active;
    const Index step = steps_of(elimination);
    const Index lower = active.columns.length(position) - 1;
    const Index upper = active.rows.length(row) - 1;
    if (!fits(elimination, step, lower, upper))
    {
        return Room::Short;
    }
    const Real value = active.value_at(position, active.offset_of(position, row));
    record(elimination, row, position, value);
    eliminate_row(elimination, step, row, position);
    eliminate_column(elimination, step, row, position);
    if (update(elimination, step) == Room::Short)
    {
        return Room::Short;
    }
    settle(elimination, step);
    return Room::Enough;
}

void pivot_logical(Elimination &elimination, Index row, Index position, Real value)
{
    const Index step = record(elimination, row, position, value);
    eliminate_row(elimination, step, row, kNone);
    elimination.active.states.positions[to_size(position)] = State::Pivoted;
    settle(elimination, step);
}

void reject(Elimination &elimination, Index position)
{
    Active &active = elimination.active;
    for (const Link link : active.columns.at<Link>(position))
    {
        active.unlink(link.index, link.slot);
        elimination.lists.rows.place(link.index, active.rows.length(link.index));
    }
    active.columns.clear(position);
    active.states.positions[to_size(position)] = State::Rejected;
    elimination.lists.columns.drop(position);
}

void complete(Elimination &elimination, const Deficiency &deficiency, Real value)
{
    drop_rejected(elimination);
    for (std::size_t k = 0; k < deficiency.rejected.size(); ++k)
    {
        append(elimination.factors, deficiency.unpivoted[k], deficiency.rejected[k], value);
    }
}

}
