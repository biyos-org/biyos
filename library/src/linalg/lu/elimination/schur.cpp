#include "linalg/lu/elimination/schur.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace biyos::linalg::lu
{

namespace
{

void scatter(Elimination &elimination, Index position) noexcept
{
    const std::span<const Link> links = elimination.active.columns.at<Link>(position);
    for (std::size_t k = 0; k < links.size(); ++k)
    {
        elimination.marks[to_size(links[k].index)] = to_index(k);
    }
}

void gather(Elimination &elimination, Index position, Index length) noexcept
{
    const std::span<const Link> links = elimination.active.columns.at<Link>(position);
    for (const Link link : links.first(to_size(length)))
    {
        elimination.marks[to_size(link.index)] = kNone;
    }
}

Index fill_of(const Elimination &elimination, std::span<const Index> rows) noexcept
{
    const auto missing = [&elimination](Index i) { return elimination.marks[to_size(i)] == kNone; };
    return to_index(static_cast<std::size_t>(std::ranges::count_if(rows, missing)));
}

void subtract(Elimination &elimination, Index step, Index position, Real multiplier) noexcept
{
    Segments<Link, Real> &columns = elimination.active.columns;
    const std::span<const Index> rows = indices_of(elimination.factors.lower, step);
    const std::span<const Real> values = values_of(elimination.factors.lower, step);
    const std::span<Real> column = columns.at<Real>(position);
    for (std::size_t k = 0; k < rows.size(); ++k)
    {
        const Index mark = elimination.marks[to_size(rows[k])];
        const Real product = values[k] * multiplier;
        if (mark == kNone)
        {
            columns.append(position, Link{.index = rows[k], .slot = kNone}, -product);
        }
        else
        {
            column[to_size(mark)] -= product;
        }
    }
}

Room update_column(Elimination &elimination, Index step, Index position, Real multiplier) noexcept
{
    Segments<Link, Real> &columns = elimination.active.columns;
    const Index length = columns.length(position);
    const std::span<const Index> rows = indices_of(elimination.factors.lower, step);
    scatter(elimination, position);
    elimination.tails[to_size(position)] = length;
    const bool reserved = columns.reserve(position, fill_of(elimination, rows));
    if (reserved)
    {
        subtract(elimination, step, position, multiplier);
        elimination.active.measure(position);
    }
    gather(elimination, position, length);
    return reserved ? Room::Enough : Room::Short;
}

void count_fills(Elimination &elimination, Index position) noexcept
{
    const std::span<const Link> links = elimination.active.columns.at<Link>(position);
    for (const Link link : links.subspan(to_size(elimination.tails[to_size(position)])))
    {
        ++elimination.counts[to_size(link.index)];
    }
}

void link_column(Elimination &elimination, Index position) noexcept
{
    Active &active = elimination.active;
    const std::span<Link> links = active.columns.at<Link>(position);
    for (Index k = elimination.tails[to_size(position)]; k < to_index(links.size()); ++k)
    {
        Link &link = links[to_size(k)];
        link.slot = active.rows.length(link.index);
        active.rows.append(link.index, Link{.index = position, .slot = k});
    }
}

Room link_fills(Elimination &elimination, Index step) noexcept
{
    const std::span<const Index> positions = indices_of(elimination.factors.upper, step);
    for (const Index j : positions)
    {
        count_fills(elimination, j);
    }
    for (const Index i : indices_of(elimination.factors.lower, step))
    {
        Index &fill = elimination.counts[to_size(i)];
        if (!elimination.active.rows.reserve(i, fill))
        {
            return Room::Short;
        }
        fill = 0;
    }
    for (const Index j : positions)
    {
        link_column(elimination, j);
    }
    return Room::Enough;
}

}

Room update(Elimination &elimination, Index step) noexcept
{
    if (indices_of(elimination.factors.lower, step).empty())
    {
        return Room::Enough;
    }
    const std::span<const Index> positions = indices_of(elimination.factors.upper, step);
    const std::span<const Real> values = values_of(elimination.factors.upper, step);
    for (std::size_t k = 0; k < positions.size(); ++k)
    {
        if (update_column(elimination, step, positions[k], values[k]) == Room::Short)
        {
            return Room::Short;
        }
    }
    return link_fills(elimination, step);
}

}
