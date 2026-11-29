#include "entries.hpp"

#include "core/numbers.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

using linalg::Block;
using linalg::Matrix;
using linalg::Pattern;

bool before(const Entry &a, const Entry &b)
{
    return a.column != b.column ? a.column < b.column : a.row < b.row;
}

bool same_place(const Entry &a, const Entry &b)
{
    return a.column == b.column && a.row == b.row;
}

std::vector<Entry> merged(std::vector<Entry> entries)
{
    std::ranges::sort(entries, before);
    std::vector<Entry> kept;
    for (const Entry &entry : entries)
    {
        if (!kept.empty() && same_place(kept.back(), entry))
        {
            kept.back().value += entry.value;
        }
        else
        {
            kept.push_back(entry);
        }
    }
    return kept;
}

}

void relabel(std::vector<Entry> &entries, const linalg::Permutation &permutation)
{
    const std::span<const Index> inverse = permutation.inverse();
    for (Entry &entry : entries)
    {
        const Index row = inverse[to_size(entry.row)];
        const Index column = inverse[to_size(entry.column)];
        entry.row = (std::max)(row, column);
        entry.column = (std::min)(row, column);
    }
}

Matrix assemble(Index n, std::vector<Entry> entries)
{
    const std::vector<Entry> kept = merged(std::move(entries));
    std::vector<Offset> starts(to_size(n) + 1, 0);
    std::vector<Index> rows;
    std::vector<Real> values;
    for (const Entry &entry : kept)
    {
        ++starts[to_size(entry.column) + 1];
        rows.push_back(entry.row);
        values.push_back(entry.value);
    }
    std::partial_sum(starts.begin(), starts.end(), starts.begin());
    return {Pattern(n, std::move(starts), std::move(rows)), std::move(values)};
}

Block dense_of(const Matrix &matrix)
{
    const Pattern &pattern = matrix.pattern();
    const std::span<const Offset> starts = pattern.starts();
    const std::span<const Index> rows = pattern.rows();
    const std::span<const Real> values = matrix.values();
    Block dense(pattern.size(), pattern.size());
    for (Index j = 0; j < pattern.size(); ++j)
    {
        const auto end = to_size(starts[to_size(j) + 1]);
        for (auto k = to_size(starts[to_size(j)]); k < end; ++k)
        {
            dense.at(rows[k], j) = values[k];
            dense.at(j, rows[k]) = values[k];
        }
    }
    return dense;
}

Block front_of(Index n, const std::vector<Entry> &entries)
{
    Block front(n, n);
    for (const Entry &entry : entries)
    {
        front.at(entry.row, entry.column) = entry.value;
        front.at(entry.column, entry.row) = entry.value;
    }
    return front;
}

}
