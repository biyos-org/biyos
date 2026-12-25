#include "linalg/dense/cholesky.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/dense/lapack.hpp"
#include "linalg/dense/symmetric.hpp"
#include "linalg/dense/tile.hpp"

#include <algorithm>
#include <string>

namespace biyos::linalg
{

namespace
{

constexpr char kObject[] = "cholesky";

void check_factor(Tile<Real> lower, Index n)
{
    if (lower.rows() != n || lower.columns() != n)
    {
        const std::string reason = "factor of " + text_of(lower.rows()) + " rows and " +
                                   text_of(lower.columns()) + " columns for order " + text_of(n);
        throw Error(ErrorKind::InvalidArgument, kObject, reason);
    }
}

bool factored(Tile<const Real> a, Tile<Real> lower)
{
    if (!finite_lower(a))
    {
        return false;
    }
    copy_lower(a, lower);
    const Index n = lower.rows();
    const Index lda = lower.stride();
    Index info = 0;
    dpotrf_(&kLower, &n, lower.data(), &lda, &info, 1);
    check_arguments(info, "dpotrf", kObject);
    return info == 0 && finite_lower(lower);
}

void fill(Tile<Real> lower, Real value)
{
    for (Index j = 0; j < lower.columns(); ++j)
    {
        std::ranges::fill(lower.column(j), value);
    }
}

}

bool cholesky(Tile<const Real> a, Tile<Real> lower)
{
    check_factor(lower, order_of(a, kObject));
    const bool good = factored(a, lower);
    if (!good)
    {
        fill(lower, kMissing);
    }
    return good;
}

}
