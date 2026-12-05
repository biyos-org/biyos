#include "utils/entries.hpp"

#include "core/numbers.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <numeric>
#include <utility>
#include <vector>

namespace biyos::bench
{

namespace
{

std::pair<Index, Index> place_of(const Entry &entry) noexcept
{
    return {entry.column, entry.row};
}

bool same_place(const Entry &a, const Entry &b) noexcept
{
    return place_of(a) == place_of(b);
}

}

linalg::Matrix assembled(Index size, std::vector<Entry> entries)
{
    for (Entry &entry : entries)
    {
        if (entry.row < entry.column)
        {
            std::swap(entry.row, entry.column);
        }
    }
    for (Index j = 0; j < size; ++j)
    {
        entries.push_back({.row = j, .column = j, .value = 0.0});
    }
    std::ranges::stable_sort(entries, {}, place_of);
    std::vector<Offset> starts(to_size(size) + 1, 0);
    std::vector<Index> rows;
    std::vector<Real> values;
    for (std::size_t k = 0; k < entries.size(); ++k)
    {
        if (k > 0 && same_place(entries[k], entries[k - 1]))
        {
            values.back() += entries[k].value;
            continue;
        }
        rows.push_back(entries[k].row);
        values.push_back(entries[k].value);
        ++starts[to_size(entries[k].column) + 1];
    }
    std::partial_sum(starts.begin(), starts.end(), starts.begin());
    return {linalg::Pattern(size, std::move(starts), std::move(rows)), std::move(values)};
}

}
