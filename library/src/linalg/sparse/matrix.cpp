#include "linalg/sparse/matrix.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>
#include <string>
#include <utility>
#include <vector>

namespace biyos::linalg
{

Matrix::Matrix(Pattern pattern, std::vector<Real> values)
    : pattern_(std::move(pattern)), values_(std::move(values))
{
    if (values_.size() != to_size(pattern_.entries()))
    {
        const std::string reason =
            text_of(values_.size()) + " values for " + text_of(pattern_.entries()) + " entries";
        throw Error(ErrorKind::InvalidArgument, "matrix", reason);
    }
}

const Pattern &Matrix::pattern() const noexcept
{
    return pattern_;
}

std::span<const Real> Matrix::values() const noexcept
{
    return values_;
}

}
