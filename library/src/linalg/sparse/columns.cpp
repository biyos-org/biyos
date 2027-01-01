#include "linalg/sparse/columns.hpp"

#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/sparse/checks.hpp"
#include "linalg/sparse/image.hpp"
#include "linalg/sparse/partner.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace biyos::linalg
{

Columns::Columns(Index height, std::vector<Offset> starts, std::vector<Index> rows)
    : height_(height), starts_(std::move(starts)), rows_(std::move(rows))
{
    if (starts_.empty())
    {
        refuse("columns", "no column starts");
    }
    if (height_ < 0)
    {
        refuse("columns", "height " + text_of(height_) + " is negative");
    }
    check_starts("columns", width(), starts_, rows_.size());
    for (Index j = 0; j < width(); ++j)
    {
        check_range(height_, j, column(j));
    }
}

Index Columns::height() const noexcept
{
    return height_;
}

Index Columns::width() const noexcept
{
    return to_index(starts_.size()) - 1;
}

Offset Columns::entries() const noexcept
{
    return starts_.back();
}

std::span<const Offset> Columns::starts() const noexcept
{
    return starts_;
}

std::span<const Index> Columns::rows() const noexcept
{
    return rows_;
}

std::span<const Index> Columns::column(Index j) const noexcept
{
    return slice(std::span(rows_), starts_, to_size(j));
}

void multiply(const Columns &columns,
              std::span<const Real> values,
              std::span<const Real> x,
              std::span<Real> y) noexcept
{
    std::ranges::fill(y, 0.0);
    for (Index j = 0; j < columns.width(); ++j)
    {
        const Offset end = columns.starts()[to_size(j) + 1];
        for (Offset p = columns.starts()[to_size(j)]; p < end; ++p)
        {
            const std::size_t at = to_size(p);
            y[to_size(columns.rows()[at])] += values[at] * x[to_size(j)];
        }
    }
}

void multiply_transposed(const Columns &columns,
                         std::span<const Real> values,
                         std::span<const Real> x,
                         std::span<Real> y) noexcept
{
    for (Index j = 0; j < columns.width(); ++j)
    {
        Real sum = 0.0;
        const Offset end = columns.starts()[to_size(j) + 1];
        for (Offset p = columns.starts()[to_size(j)]; p < end; ++p)
        {
            const std::size_t at = to_size(p);
            sum += values[at] * x[to_size(columns.rows()[at])];
        }
        y[to_size(j)] = sum;
    }
}

void multiply_both(const Columns &columns,
                   std::span<const Real> values,
                   std::span<const Real> x,
                   std::span<const Real> z,
                   const Image &product,
                   const Image &transposed) noexcept
{
    const std::span<const Offset> starts = columns.starts();
    const std::size_t width = to_size(columns.width());
    product.clear();
    for (std::size_t j = 0; j < width; ++j)
    {
        const std::span<const Index> rows = slice(columns.rows(), starts, j);
        const std::span<const Real> column = slice(values, starts, j);
        Image::Row sum;
        for (std::size_t k = 0; k < rows.size(); ++k)
        {
            const std::size_t i = to_size(rows[k]);
            product.add(i, column[k] * x[j]);
            sum.add(column[k] * z[i]);
        }
        transposed.set(j, sum);
    }
}

}
