#include "linalg/residual/symmetric.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <string>

namespace biyos::linalg
{

namespace
{

Real taken(Real value, bool absolute) noexcept
{
    return absolute ? std::abs(value) : value;
}

}

Symmetric::Symmetric(const Matrix &matrix) : Symmetric(matrix.pattern(), matrix.values()) {}

Symmetric::Symmetric(const Pattern &pattern, std::span<const Real> values)
    : pattern_(pattern), values_(values)
{
    if (values_.size() != to_size(pattern_.entries()))
    {
        const std::string reason =
            text_of(values_.size()) + " values for " + text_of(pattern_.entries()) + " entries";
        throw Error(ErrorKind::InvalidArgument, "symmetric", reason);
    }
}

void Symmetric::apply(std::span<const Real> x, std::span<Real> y) const
{
    product(x, y, false);
}

void Symmetric::apply_abs(std::span<const Real> x, std::span<Real> y) const
{
    product(x, y, true);
}

void Symmetric::product(std::span<const Real> x, std::span<Real> y, bool absolute) const
{
    std::ranges::fill(y, 0.0);
    for (Index j = 0; j < pattern_.size(); ++j)
    {
        const std::size_t column = to_size(j);
        for (Offset k = pattern_.starts()[column]; k < pattern_.starts()[column + 1]; ++k)
        {
            const std::size_t row = to_size(pattern_.rows()[to_size(k)]);
            const Real a = taken(values_[to_size(k)], absolute);
            y[row] += a * x[column];
            if (row != column)
            {
                y[column] += a * x[row];
            }
        }
    }
}

}
