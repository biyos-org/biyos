#include "linalg/sparse/pattern.hpp"

#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/sparse/checks.hpp"
#include "linalg/sparse/partner.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace biyos::linalg
{

namespace
{

void check_rows(Index size, Index j, std::span<const Index> rows)
{
    check_range(size, j, rows);
    for (const Index row : rows)
    {
        if (row < j)
        {
            refuse(column_name(j), "upper entry in row " + text_of(row));
        }
    }
}

void check_order(Index j, std::span<const Index> rows)
{
    for (std::size_t k = 1; k < rows.size(); ++k)
    {
        if (rows[k] == rows[k - 1])
        {
            refuse(column_name(j), "repeated row " + text_of(rows[k]));
        }
        if (rows[k] < rows[k - 1])
        {
            refuse(column_name(j), "unsorted rows");
        }
    }
}

void check_column(Index size, Index j, std::span<const Index> rows)
{
    check_rows(size, j, rows);
    check_order(j, rows);
    if (std::ranges::find(rows, j) == rows.end())
    {
        refuse(column_name(j), "missing diagonal");
    }
}

}

Pattern::Pattern(Index size, std::vector<Offset> starts, std::vector<Index> rows)
    : size_(size), starts_(std::move(starts)), rows_(std::move(rows))
{
    check_starts("pattern", size_, starts_, rows_.size());
    for (Index j = 0; j < size_; ++j)
    {
        check_column(size_, j, column(j));
    }
}

Index Pattern::size() const noexcept
{
    return size_;
}

Offset Pattern::entries() const noexcept
{
    return starts_.back();
}

std::span<const Offset> Pattern::starts() const noexcept
{
    return starts_;
}

std::span<const Index> Pattern::rows() const noexcept
{
    return rows_;
}

std::span<const Index> Pattern::column(Index j) const noexcept
{
    return slice(std::span(rows_), starts_, to_size(j));
}

}
