#include "model/evaluation/differences/groups.hpp"

#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "expr/evaluation/hessian/coloring.hpp"
#include "expr/evaluation/hessian/elements.hpp"
#include "model/expressions/callbacks.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

namespace biyos::differences
{

namespace
{

constexpr Index kNone = -1;

struct Distinct
{
    std::vector<IndexPair> pairs;
    std::vector<Offset> entries;
};

struct Lists
{
    std::vector<Offset> starts;
    std::vector<Index> items;

    std::span<const Index> of(Index key) const noexcept
    {
        return slice(std::span<const Index>(items), starts, to_size(key));
    }
};

Distinct distinct_of(std::span<const IndexPair> pairs)
{
    std::vector<std::size_t> order(pairs.size());
    std::iota(order.begin(), order.end(), 0);
    std::ranges::stable_sort(order, {}, [&](std::size_t p) { return pairs[p]; });
    std::vector<bool> repeated(pairs.size(), false);
    for (std::size_t k = 1; k < order.size(); ++k)
    {
        repeated[order[k]] = pairs[order[k]] == pairs[order[k - 1]];
    }
    Distinct distinct;
    for (std::size_t p = 0; p < pairs.size(); ++p)
    {
        if (!repeated[p])
        {
            distinct.pairs.push_back(pairs[p]);
            distinct.entries.push_back(to_offset(p));
        }
    }
    return distinct;
}

Lists lists_of(std::span<const IndexPair> pairs,
               std::size_t size,
               Index IndexPair::*key,
               Index IndexPair::*value)
{
    Lists lists{.starts = std::vector<Offset>(size + 1, 0), .items = {}};
    lists.items.resize(pairs.size());
    for (const IndexPair &pair : pairs)
    {
        ++lists.starts[to_size(pair.*key) + 1];
    }
    std::partial_sum(lists.starts.begin(), lists.starts.end(), lists.starts.begin());
    std::vector<Offset> next(lists.starts.begin(), lists.starts.end() - 1);
    for (const IndexPair &pair : pairs)
    {
        lists.items[to_size(next[to_size(pair.*key)]++)] = pair.*value;
    }
    return lists;
}

Index longest_of(const Lists &lists) noexcept
{
    Offset longest = 0;
    for (std::size_t k = 0; k + 1 < lists.starts.size(); ++k)
    {
        longest = (std::max)(longest, lists.starts[k + 1] - lists.starts[k]);
    }
    return to_index(to_size(longest));
}

void forbid(std::span<const Index> row,
            std::span<const Index> colors,
            std::span<Index> stamps,
            Index column) noexcept
{
    for (const Index other : row)
    {
        if (colors[to_size(other)] != kNone)
        {
            stamps[to_size(colors[to_size(other)])] = column;
        }
    }
}

std::vector<Index> column_colors(const Lists &rows, const Lists &columns, std::size_t count)
{
    std::vector<Index> colors(count, kNone);
    std::vector<Index> stamps(count, kNone);
    for (Index j = 0; j < to_index(count); ++j)
    {
        for (const Index row : columns.of(j))
        {
            forbid(rows.of(row), colors, stamps, j);
        }
        Index color = 0;
        while (stamps[to_size(color)] == j)
        {
            ++color;
        }
        colors[to_size(j)] = color;
    }
    return colors;
}

bool unread(const Group &group) noexcept
{
    return group.reads.empty();
}

Grouping grouping_of(std::span<const Index> colors, std::span<const Read> reads, Index longest)
{
    Index count = 0;
    for (const Read &read : reads)
    {
        count = (std::max)(count, colors[to_size(read.column)] + 1);
    }
    std::vector<Group> groups(to_size(count));
    std::vector<bool> perturbed(colors.size(), false);
    for (const Read &read : reads)
    {
        groups[to_size(colors[to_size(read.column)])].reads.push_back(read);
        perturbed[to_size(read.column)] = true;
    }
    for (std::size_t j = 0; j < colors.size(); ++j)
    {
        if (perturbed[j])
        {
            groups[to_size(colors[j])].columns.push_back(to_index(j));
        }
    }
    std::erase_if(groups, unread);
    return {.groups = std::move(groups), .longest = longest};
}

Index symmetric_longest(std::span<const IndexPair> pairs, std::size_t size)
{
    std::vector<Index> counts(size, 0);
    for (const IndexPair &pair : pairs)
    {
        ++counts[to_size(pair.row)];
        if (pair.row != pair.column)
        {
            ++counts[to_size(pair.column)];
        }
    }
    return counts.empty() ? 0 : *std::ranges::max_element(counts);
}

std::vector<Read> reads_of(const Distinct &distinct)
{
    std::vector<Read> reads;
    reads.reserve(distinct.pairs.size());
    for (std::size_t k = 0; k < distinct.pairs.size(); ++k)
    {
        const IndexPair &pair = distinct.pairs[k];
        reads.push_back({.entry = distinct.entries[k], .row = pair.row, .column = pair.column});
    }
    return reads;
}

IndexPair upper_of(const IndexPair &pair) noexcept
{
    return {.row = (std::min)(pair.row, pair.column), .column = (std::max)(pair.row, pair.column)};
}

bool full(std::span<const IndexPair> pairs, std::size_t size)
{
    std::vector<IndexPair> upper;
    upper.reserve(pairs.size());
    std::ranges::transform(pairs, std::back_inserter(upper), upper_of);
    std::ranges::sort(upper);
    const auto repeats = std::ranges::unique(upper);
    upper.erase(repeats.begin(), repeats.end());
    return upper.size() == size * (size + 1) / 2;
}

Grouping single_groups(const Distinct &distinct, std::size_t size)
{
    std::vector<Index> colors(size);
    std::iota(colors.begin(), colors.end(), 0);
    return grouping_of(colors, reads_of(distinct), symmetric_longest(distinct.pairs, size));
}

}

Grouping jacobian_groups(std::span<const IndexPair> pairs, std::size_t rows, std::size_t columns)
{
    const Distinct distinct = distinct_of(pairs);
    const Lists row_lists = lists_of(distinct.pairs, rows, &IndexPair::row, &IndexPair::column);
    const Lists column_lists =
        lists_of(distinct.pairs, columns, &IndexPair::column, &IndexPair::row);
    const std::vector<Index> colors = column_colors(row_lists, column_lists, columns);
    return grouping_of(colors, reads_of(distinct), longest_of(row_lists));
}

Grouping hessian_groups(std::span<const IndexPair> pairs, std::size_t size)
{
    const Distinct distinct = distinct_of(pairs);
    if (full(distinct.pairs, size))
    {
        return single_groups(distinct, size);
    }
    std::vector<Entry> entries;
    entries.reserve(distinct.pairs.size());
    for (const IndexPair &pair : distinct.pairs)
    {
        entries.push_back({.row = pair.row, .column = pair.column});
    }
    const Coloring coloring = star_coloring(entries, size);
    std::vector<Read> reads;
    reads.reserve(coloring.reads.size());
    for (const biyos::Read &read : coloring.reads)
    {
        const IndexPair &pair = distinct.pairs[to_size(read.part)];
        const Index other = read.row == pair.row ? pair.column : pair.row;
        reads.push_back(
            {.entry = distinct.entries[to_size(read.part)], .row = read.row, .column = other});
    }
    return grouping_of(coloring.colors, reads, symmetric_longest(distinct.pairs, size));
}

}
