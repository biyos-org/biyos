#include "linalg/sparse/block.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::linalg
{

namespace
{

Index counted(std::string_view noun, Index count)
{
    if (count < 0)
    {
        const std::string reason = std::string(noun) + " " + text_of(count) + " is negative";
        throw Error(ErrorKind::InvalidArgument, "block", reason);
    }
    return count;
}

}

Block::Block(Index rows, Index columns)
    : rows_(counted("rows", rows)), columns_(counted("columns", columns)),
      values_(to_size(rows_) * to_size(columns_))
{
}

Index Block::rows() const noexcept
{
    return rows_;
}

Index Block::columns() const noexcept
{
    return columns_;
}

std::span<Real> Block::values() noexcept
{
    return values_;
}

std::span<const Real> Block::values() const noexcept
{
    return values_;
}

std::span<Real> Block::column(Index j) noexcept
{
    return std::span(values_).subspan(to_size(j) * to_size(rows_), to_size(rows_));
}

std::span<const Real> Block::column(Index j) const noexcept
{
    return std::span(values_).subspan(to_size(j) * to_size(rows_), to_size(rows_));
}

Real &Block::at(Index i, Index j) noexcept
{
    return column(j)[to_size(i)];
}

Real Block::at(Index i, Index j) const noexcept
{
    return column(j)[to_size(i)];
}

}
