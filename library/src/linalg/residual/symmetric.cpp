#include "linalg/residual/symmetric.hpp"

#include "core/numbers.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::linalg
{

namespace
{

Real taken(Real value, bool absolute) noexcept
{
    return absolute ? std::abs(value) : value;
}

}

Symmetric::Symmetric(const Matrix &matrix) noexcept : matrix_(matrix) {}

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
    const Pattern &pattern = matrix_.pattern();
    const std::span<const Real> values = matrix_.values();
    std::ranges::fill(y, 0.0);
    for (Index j = 0; j < pattern.size(); ++j)
    {
        const std::size_t column = to_size(j);
        for (Offset k = pattern.starts()[column]; k < pattern.starts()[column + 1]; ++k)
        {
            const std::size_t row = to_size(pattern.rows()[to_size(k)]);
            const Real a = taken(values[to_size(k)], absolute);
            y[row] += a * x[column];
            if (row != column)
            {
                y[column] += a * x[row];
            }
        }
    }
}

}
