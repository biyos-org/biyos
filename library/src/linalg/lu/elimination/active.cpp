#include "linalg/lu/elimination/active.hpp"

#include "linalg/vector/norm.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace biyos::linalg::lu
{

void Active::reset(Index size, Offset entries, Offset pattern)
{
    columns.reset(size, entries);
    rows.reset(size, pattern);
    scales.assign(to_size(size), Scale{.largest = 0.0, .floor = 0.0, .above = 0, .stale = false});
    states.positions.assign(to_size(size), State::Active);
    states.rows.assign(to_size(size), State::Active);
}

Index Active::offset_of(Index position, Index row) const noexcept
{
    const std::span<const Link> links = columns.at<Link>(position);
    const auto found = std::ranges::find(links, row, &Link::index);
    return to_index(static_cast<std::size_t>(found - links.begin()));
}

Real Active::value_at(Index position, Index slot) const noexcept
{
    return columns.at<Real>(position)[to_size(slot)];
}

bool Active::above_floor(Index position, Real value) const noexcept
{
    return std::abs(value) > scales[to_size(position)].floor;
}

bool Active::viable(Index position) const noexcept
{
    const Scale &scale = scales[to_size(position)];
    return scale.above > 0 && std::isfinite(scale.largest);
}

Real Active::largest(Index position) noexcept
{
    if (scales[to_size(position)].stale)
    {
        measure(position);
    }
    return scales[to_size(position)].largest;
}

void Active::measure(Index position) noexcept
{
    const std::span<const Real> values = columns.at<Real>(position);
    Scale &scale = scales[to_size(position)];
    const auto above = [&scale](Real value) { return std::abs(value) > scale.floor; };
    scale.largest = infinity_norm(values);
    scale.above = to_index(static_cast<std::size_t>(std::ranges::count_if(values, above)));
    scale.stale = false;
}

Real Active::take(Index position, Index slot) noexcept
{
    const Real value = value_at(position, slot);
    Scale &scale = scales[to_size(position)];
    scale.above -= above_floor(position, value) ? 1 : 0;
    scale.stale = scale.stale || !(std::abs(value) < scale.largest);
    columns.erase(position, slot);
    if (slot < columns.length(position))
    {
        const Link moved = columns.at<Link>(position)[to_size(slot)];
        rows.at<Link>(moved.index)[to_size(moved.slot)].slot = slot;
    }
    return value;
}

void Active::unlink(Index row, Index slot) noexcept
{
    rows.erase(row, slot);
    if (slot < rows.length(row))
    {
        const Link moved = rows.at<Link>(row)[to_size(slot)];
        columns.at<Link>(moved.index)[to_size(moved.slot)].slot = slot;
    }
}

}
