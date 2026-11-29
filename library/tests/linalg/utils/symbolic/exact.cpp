#include "symbolic/exact.hpp"

#include "core/numbers.hpp"
#include "graphs.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"

#include <algorithm>
#include <cstddef>
#include <set>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

constexpr Index kRoot = -1;

std::vector<Index> parents_of(const std::vector<std::vector<Index>> &below)
{
    std::vector<Index> parent;
    for (const std::vector<Index> &rows : below)
    {
        parent.push_back(rows.empty() ? kRoot : rows.front());
    }
    return parent;
}

std::vector<Index> row_counts(const std::vector<std::vector<Index>> &below)
{
    std::vector<Index> rows(below.size(), 1);
    for (const std::vector<Index> &column : below)
    {
        for (const Index i : column)
        {
            ++rows[to_size(i)];
        }
    }
    return rows;
}

std::vector<Index> column_counts(const std::vector<std::vector<Index>> &below)
{
    std::vector<Index> columns;
    for (const std::vector<Index> &rows : below)
    {
        columns.push_back(1 + to_index(rows.size()));
    }
    return columns;
}

Index children_of(const Exact &exact, Index j)
{
    Index count = 0;
    for (const Index p : exact.parent)
    {
        if (p == j)
        {
            ++count;
        }
    }
    return count;
}

bool continues(const Exact &exact, Index j)
{
    const std::vector<Index> &rows = exact.below[to_size(j)];
    const std::vector<Index> &next = exact.below[to_size(j) + 1];
    if (rows.empty() || rows.front() != j + 1 || children_of(exact, j + 1) != 1)
    {
        return false;
    }
    return std::ranges::equal(std::vector<Index>(rows.begin() + 1, rows.end()), next);
}

}

Exact exact_of(const linalg::Pattern &pattern, const linalg::Permutation &permutation)
{
    std::vector<std::vector<Index>> below = factored(pattern, permutation);
    std::vector<Index> parent = parents_of(below);
    std::vector<Index> rows = row_counts(below);
    std::vector<Index> columns = column_counts(below);
    return {.below = std::move(below),
            .parent = std::move(parent),
            .rows = std::move(rows),
            .columns = std::move(columns)};
}

Offset entries_of(const Exact &exact)
{
    Offset entries = 0;
    for (const Index count : exact.columns)
    {
        entries += count;
    }
    return entries;
}

Offset flops_of(const Exact &exact)
{
    Offset flops = 0;
    for (const Index count : exact.columns)
    {
        flops += Offset{count} * count - 1;
    }
    return flops;
}

std::vector<Index> fundamental_of(const Exact &exact)
{
    const Index n = to_index(exact.below.size());
    std::vector<Index> starts{0};
    for (Index j = 0; j + 1 < n; ++j)
    {
        if (!continues(exact, j))
        {
            starts.push_back(j + 1);
        }
    }
    if (n > 0)
    {
        starts.push_back(n);
    }
    return starts;
}

std::vector<Index> rows_outside(const Exact &exact, Index start, Index stop)
{
    std::set<Index> rows;
    for (Index j = start; j < stop; ++j)
    {
        for (const Index i : exact.below[to_size(j)])
        {
            if (i >= stop)
            {
                rows.insert(i);
            }
        }
    }
    return {rows.begin(), rows.end()};
}

}
