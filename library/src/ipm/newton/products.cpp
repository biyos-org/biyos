#include "ipm/newton/products.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "ipm/newton/constraints.hpp"
#include "ipm/newton/entries.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

namespace biyos::ipm::newton
{

using linalg::Columns;

namespace
{

using Tails = std::vector<std::vector<Index>>;

bool increasing(std::span<const Index> rows)
{
    return std::ranges::adjacent_find(rows, std::ranges::greater_equal()) == rows.end();
}

void check_order(const Columns &jacobian, std::span<const Index> columns)
{
    for (const Index j : columns)
    {
        if (!increasing(jacobian.column(j)))
        {
            throw Error(ErrorKind::Internal, "products", "a column without increasing rows");
        }
    }
}

Columns members_of(const Columns &jacobian, std::span<const Index> columns)
{
    std::vector<Offset> starts(to_size(jacobian.height()) + 1, 0);
    for (const Index j : columns)
    {
        for (const Index i : jacobian.column(j))
        {
            ++starts[to_size(i) + 1];
        }
    }
    std::partial_sum(starts.begin(), starts.end(), starts.begin());
    std::vector<Offset> next(starts.begin(), starts.end() - 1);
    std::vector<Index> members(to_size(starts.back()));
    for (const Index j : columns)
    {
        for (const Index i : jacobian.column(j))
        {
            members[to_size(next[to_size(i)]++)] = j;
        }
    }
    return {jacobian.width(), std::move(starts), std::move(members)};
}

Tails tails_of(const Entries &border, Index size)
{
    Tails tails(to_size(size));
    for (const Entry &entry : border)
    {
        tails[to_size(entry.column)].push_back(entry.row);
    }
    return tails;
}

void append(std::span<const Index> part, std::vector<Index> &rows)
{
    rows.insert(rows.end(), part.begin(), part.end());
}

}

Real products_of(const Columns &jacobian, std::span<const Index> columns) noexcept
{
    Real total = 0.0;
    for (const Index j : columns)
    {
        const Real length = static_cast<Real>(jacobian.column(j).size());
        total += 0.5 * length * (length + 1.0);
    }
    return total;
}

void Products::prepare(const Columns &jacobian, std::span<const Index> columns)
{
    check_order(jacobian, columns);
    members_ = members_of(jacobian, columns);
    sums_.assign(to_size(jacobian.height()), 0.0);
    rewind(jacobian);
    entries_ = 0;
    for (Index i = 0; i < jacobian.height(); ++i)
    {
        entries_ += to_offset(reach(jacobian, i).size());
    }
}

Offset Products::entries() const noexcept
{
    return entries_;
}

linalg::Pattern Products::pattern(const Columns &jacobian, const Entries &border, Index width)
{
    const Index size = jacobian.height() + width;
    const Tails tails = tails_of(border, size);
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    starts.reserve(tails.size() + 1);
    rows.reserve(to_size(entries_) + border.size());
    rewind(jacobian);
    for (Index i = 0; i < size; ++i)
    {
        if (i < jacobian.height())
        {
            const std::span<Index> reached = reach(jacobian, i);
            std::ranges::sort(reached);
            append(reached, rows);
        }
        append(tails[to_size(i)], rows);
        starts.push_back(to_offset(rows.size()));
    }
    return {size, std::move(starts), std::move(rows)};
}

void Products::rewind(const Columns &jacobian)
{
    next_.assign(jacobian.starts().begin(), jacobian.starts().end());
    seen_.assign(to_size(jacobian.height()), -1);
}

std::span<Index> Products::reach(const Columns &jacobian, Index column)
{
    seen_[to_size(column)] = column;
    reached_.assign(1, column);
    for (const Index j : members_.column(column))
    {
        const Range range = advance(jacobian, j);
        for (std::size_t p = range.first; p < range.last; ++p)
        {
            const Index row = jacobian.rows()[p];
            if (std::exchange(seen_[to_size(row)], column) != column)
            {
                reached_.push_back(row);
            }
        }
    }
    return reached_;
}

Products::Range Products::advance(const Columns &jacobian, Index j) noexcept
{
    const std::size_t first = to_size(next_[to_size(j)]++);
    return {.first = first, .last = to_size(jacobian.starts()[to_size(j) + 1])};
}

void Products::add(const linalg::Pattern &pattern,
                   const Constraints &constraints,
                   std::span<const Real> pivots,
                   std::span<Real> values) noexcept
{
    const Columns &jacobian = constraints.jacobian();
    const std::span<const Index> rows = jacobian.rows();
    const std::span<const Real> entries = constraints.values();
    std::ranges::copy(jacobian.starts(), next_.begin());
    for (Index i = 0; i < jacobian.height(); ++i)
    {
        for (const Index j : members_.column(i))
        {
            const Range range = advance(jacobian, j);
            const Real value = entries[range.first];
            const Real pivot = pivots[to_size(j)];
            for (std::size_t p = range.first; p < range.last; ++p)
            {
                sums_[to_size(rows[p])] += entries[p] * value / pivot;
            }
        }
        collect(pattern, i, values);
    }
}

void Products::collect(const linalg::Pattern &pattern,
                       Index column,
                       std::span<Real> values) noexcept
{
    const std::span<const Index> rows = pattern.column(column);
    const std::size_t start = to_size(pattern.starts()[to_size(column)]);
    for (std::size_t k = 0; k < rows.size() && to_size(rows[k]) < sums_.size(); ++k)
    {
        values[start + k] += std::exchange(sums_[to_size(rows[k])], 0.0);
    }
}

}
