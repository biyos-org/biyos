#include "linalg/residual/vectors.hpp"

#include "core/numbers.hpp"

#include <memory>
#include <span>

namespace biyos::linalg
{

void Vectors::reserve(Index rows, Index columns)
{
    values_.reset();
    values_ = std::make_unique_for_overwrite<Real[]>(to_size(rows) * to_size(columns));
    rows_ = rows;
    columns_ = columns;
}

Index Vectors::columns() const noexcept
{
    return columns_;
}

std::span<Real> Vectors::column(Index j) noexcept
{
    return {values_.get() + to_size(j) * to_size(rows_), to_size(rows_)};
}

}
