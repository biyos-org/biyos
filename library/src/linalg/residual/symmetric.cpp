#include "linalg/residual/symmetric.hpp"

#include "core/env/error.hpp"
#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/sparse/image.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>

namespace biyos::linalg
{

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
    const std::span<const Offset> starts = pattern_.starts();
    const std::size_t size = to_size(pattern_.size());
    std::ranges::fill(y, 0.0);
    for (std::size_t j = 0; j < size; ++j)
    {
        const std::span<const Index> rows = slice(pattern_.rows(), starts, j);
        const std::span<const Real> values = slice(values_, starts, j);
        Real sum = y[j] + values.front() * x[j];
        for (std::size_t k = 1; k < rows.size(); ++k)
        {
            const std::size_t i = to_size(rows[k]);
            y[i] += values[k] * x[j];
            sum += values[k] * x[i];
        }
        y[j] = sum;
    }
}

void Symmetric::apply(std::span<const Real> x, const Image &y) const
{
    const std::span<const Offset> starts = pattern_.starts();
    const std::size_t size = to_size(pattern_.size());
    y.clear();
    for (std::size_t j = 0; j < size; ++j)
    {
        const std::span<const Index> rows = slice(pattern_.rows(), starts, j);
        const std::span<const Real> values = slice(values_, starts, j);
        Image::Row sum = y.row(j);
        sum.add(values.front() * x[j]);
        for (std::size_t k = 1; k < rows.size(); ++k)
        {
            const std::size_t i = to_size(rows[k]);
            y.add(i, values[k] * x[j]);
            sum.add(values[k] * x[i]);
        }
        y.set(j, sum);
    }
}

}
