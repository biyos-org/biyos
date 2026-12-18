#include "ipm/newton/entries.hpp"

#include "core/numbers.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <span>
#include <utility>
#include <vector>

namespace biyos::ipm::newton
{

using linalg::Pattern;

namespace
{

bool on_diagonal(const Entry &entry) noexcept
{
    return entry.row == entry.column;
}

}

Entry lower(Index i, Index j) noexcept
{
    return {.row = (std::max)(i, j), .column = (std::min)(i, j)};
}

Entries hessian_entries(const Pattern &hessian)
{
    Entries entries;
    entries.reserve(to_size(hessian.entries()));
    for (Index j = 0; j < hessian.size(); ++j)
    {
        for (const Index i : hessian.column(j))
        {
            entries.push_back({.row = i, .column = j});
        }
    }
    return entries;
}

Entries jacobian_entries(const linalg::Columns &jacobian, Index shift)
{
    Entries entries;
    entries.reserve(to_size(jacobian.entries()));
    for (Index j = 0; j < jacobian.width(); ++j)
    {
        for (const Index i : jacobian.column(j))
        {
            entries.push_back({.row = shift + i, .column = j});
        }
    }
    return entries;
}

Entries member_entries(std::span<const Index> members, Index columns, Index shift)
{
    Entries entries;
    entries.reserve(members.size());
    for (std::size_t k = 0; k < members.size(); ++k)
    {
        entries.push_back({.row = shift + members[k], .column = columns + to_index(k)});
    }
    return entries;
}

Entries diagonal_entries(Index size)
{
    Entries entries;
    entries.reserve(to_size(size));
    for (Index k = 0; k < size; ++k)
    {
        entries.push_back({.row = k, .column = k});
    }
    return entries;
}

bool all_diagonal(const Entries &entries) noexcept
{
    return std::ranges::all_of(entries, on_diagonal);
}

Pattern pattern_of(Index size, std::initializer_list<std::reference_wrapper<const Entries>> groups)
{
    std::vector<std::vector<Index>> columns(to_size(size));
    for (const Entries &group : groups)
    {
        for (const Entry &entry : group)
        {
            columns[to_size(entry.column)].push_back(entry.row);
        }
    }
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    for (std::vector<Index> &column : columns)
    {
        std::ranges::sort(column);
        const auto [last, end] = std::ranges::unique(column);
        rows.insert(rows.end(), column.begin(), last);
        starts.push_back(to_offset(rows.size()));
    }
    return {size, std::move(starts), std::move(rows)};
}

std::vector<Offset> slots_of(const Pattern &pattern, const Entries &entries)
{
    std::vector<Offset> slots;
    slots.reserve(entries.size());
    for (const Entry &entry : entries)
    {
        const std::span<const Index> rows = pattern.column(entry.column);
        const auto at = std::ranges::lower_bound(rows, entry.row);
        slots.push_back(pattern.starts()[to_size(entry.column)] + (at - rows.begin()));
    }
    return slots;
}

}
