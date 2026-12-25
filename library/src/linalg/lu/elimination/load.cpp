#include "linalg/lu/elimination/load.hpp"

#include "core/numeric/tolerances.hpp"
#include "linalg/lu/elimination/active.hpp"
#include "linalg/vector/norm.hpp"

#include <span>

namespace biyos::linalg::lu
{

namespace
{

void load_column(Elimination &elimination,
                 const Source &source,
                 Index position,
                 Index j,
                 Real small)
{
    Active &active = elimination.active;
    const std::span<const Index> rows = source.columns.column(j);
    const std::span<const Real> values = column_values(source, j);
    const Real largest = infinity_norm(values);
    elimination.factors.norms[to_size(position)] = largest;
    active.scales[to_size(position)].floor = Tolerances::pivot_floor(small, largest);
    if (!active.above_floor(position, largest))
    {
        active.states.positions[to_size(position)] = State::Rejected;
        return;
    }
    active.columns.open(position, to_index(rows.size()));
    for (std::size_t k = 0; k < rows.size(); ++k)
    {
        active.columns.append(position, Link{.index = rows[k], .slot = kNone}, values[k]);
        ++elimination.counts[to_size(rows[k])];
    }
    active.measure(position);
}

void link_rows(Active &active, Index position) noexcept
{
    const std::span<Link> links = active.columns.at<Link>(position);
    for (std::size_t k = 0; k < links.size(); ++k)
    {
        links[k].slot = active.rows.length(links[k].index);
        active.rows.append(links[k].index, Link{.index = position, .slot = to_index(k)});
    }
}

void load_rows(Elimination &elimination)
{
    Active &active = elimination.active;
    const Index size = active.size();
    for (Index i = 0; i < size; ++i)
    {
        Index &length = elimination.counts[to_size(i)];
        active.rows.open(i, length);
        length = 0;
    }
    for (Index position = 0; position < size; ++position)
    {
        link_rows(active, position);
        elimination.lists.columns.place(position, active.columns.length(position));
    }
    for (Index i = 0; i < size; ++i)
    {
        elimination.lists.rows.place(i, active.rows.length(i));
    }
}

void place_logical(Elimination &elimination, Index row, Index position, Real value)
{
    if (elimination.active.states.rows[to_size(row)] != State::Active)
    {
        elimination.active.states.positions[to_size(position)] = State::Rejected;
        return;
    }
    pivot_logical(elimination, row, position, value);
}

}

Offset entries_of(const Source &source, std::span<const Index> chosen) noexcept
{
    Offset entries = 0;
    for (const Index j : chosen)
    {
        if (j < source.columns.width())
        {
            entries += to_offset(source.columns.column(j).size());
        }
    }
    return entries;
}

void load(Elimination &elimination, const Source &source, std::span<const Index> chosen, Real small)
{
    for (std::size_t t = 0; t < chosen.size(); ++t)
    {
        if (chosen[t] < source.columns.width())
        {
            load_column(elimination, source, to_index(t), chosen[t], small);
        }
    }
    load_rows(elimination);
}

void logicals(Elimination &elimination, const Source &source, std::span<const Index> chosen)
{
    const Index width = source.columns.width();
    const Real value = value_of(source.logical);
    for (std::size_t t = 0; t < chosen.size(); ++t)
    {
        if (chosen[t] >= width)
        {
            place_logical(elimination, chosen[t] - width, to_index(t), value);
        }
    }
}

}
