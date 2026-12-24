#include "linalg/lu/upper.hpp"

#include "core/env/error.hpp"

#include <algorithm>
#include <numeric>
#include <span>

namespace biyos::linalg::lu
{

namespace
{

void check_room(bool room)
{
    if (!room)
    {
        throw Error(ErrorKind::Internal, "LU update", "ran out of room for U");
    }
}

std::vector<Index> column_lengths(const Factors &factors, Index size)
{
    std::vector<Index> lengths(to_size(size), 0);
    for (const Index position : factors.upper.indices)
    {
        ++lengths[to_size(position)];
    }
    return lengths;
}

void open_columns(Upper &upper, const Factors &factors, Index size)
{
    const std::vector<Index> lengths = column_lengths(factors, size);
    for (Index position = 0; position < size; ++position)
    {
        upper.columns.open(position, lengths[to_size(position)]);
    }
}

void load_rows(Upper &upper, const Factors &factors)
{
    const Index steps = to_index(factors.pivots.size());
    for (Index k = 0; k < steps; ++k)
    {
        const std::span<const Index> positions = indices_of(factors.upper, k);
        const std::span<const Real> values = values_of(factors.upper, k);
        upper.rows.open(k, to_index(positions.size()));
        for (std::size_t q = 0; q < positions.size(); ++q)
        {
            insert(upper, k, positions[q], values[q]);
        }
    }
}

void relink_row(Upper &upper, Link moved, Index slot) noexcept
{
    upper.rows.at<Link>(moved.index)[to_size(moved.slot)].slot = slot;
}

void relink_column(Upper &upper, Link moved, Index slot) noexcept
{
    upper.columns.at<Link>(moved.index)[to_size(moved.slot)].slot = slot;
}

}

void load(Upper &upper, const Factors &factors, Index size, Offset store)
{
    const Index steps = to_index(factors.pivots.size());
    const Offset capacity = 2 * (to_offset(factors.upper.indices.size()) + store) + size;
    upper.rows.reset(steps, capacity);
    upper.columns.reset(size, capacity);
    upper.diagonal = factors.pivots;
    upper.steps.assign(to_size(size), kNone);
    for (Index k = 0; k < steps; ++k)
    {
        upper.steps[to_size(factors.positions[to_size(k)])] = k;
    }
    upper.order.resize(to_size(steps));
    std::iota(upper.order.begin(), upper.order.end(), 0);
    upper.ranks = upper.order;
    upper.entries = 0;
    open_columns(upper, factors, size);
    load_rows(upper, factors);
}

void detach_column(Upper &upper, Index position) noexcept
{
    const std::span<const Link> links = upper.columns.at<Link>(position);
    for (const Link link : links)
    {
        upper.rows.erase(link.index, link.slot);
        if (link.slot < upper.rows.length(link.index))
        {
            relink_column(upper, upper.rows.at<Link>(link.index)[to_size(link.slot)], link.slot);
        }
    }
    upper.entries -= to_offset(links.size());
    upper.columns.clear(position);
}

void detach_row(Upper &upper, Index step) noexcept
{
    const std::span<const Link> links = upper.rows.at<Link>(step);
    for (const Link link : links)
    {
        upper.columns.erase(link.index, link.slot);
        if (link.slot < upper.columns.length(link.index))
        {
            relink_row(upper, upper.columns.at<Link>(link.index)[to_size(link.slot)], link.slot);
        }
    }
    upper.entries -= to_offset(links.size());
    upper.rows.clear(step);
}

void reserve_column(Upper &upper, Index position, Index count)
{
    check_room(upper.columns.reserve(position, count));
}

void insert(Upper &upper, Index step, Index position, Real value)
{
    check_room(upper.rows.reserve(step, 1) && upper.columns.reserve(position, 1));
    const Index row_slot = upper.rows.length(step);
    const Index column_slot = upper.columns.length(position);
    upper.rows.append(step, Link{.index = position, .slot = column_slot}, value);
    upper.columns.append(position, Link{.index = step, .slot = row_slot});
    ++upper.entries;
}

void move_last(Upper &upper, Index step) noexcept
{
    const auto first = upper.order.begin() + upper.ranks[to_size(step)];
    std::rotate(first, first + 1, upper.order.end());
    for (auto at = first; at != upper.order.end(); ++at)
    {
        upper.ranks[to_size(*at)] = to_index(static_cast<std::size_t>(at - upper.order.begin()));
    }
}

}
