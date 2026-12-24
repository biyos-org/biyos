#include "linalg/dense/cholesky.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/dense/lapack.hpp"
#include "linalg/dense/symmetric.hpp"
#include "linalg/dense/tile.hpp"

#include <string>

namespace biyos::linalg
{

namespace
{

constexpr char kObject[] = "cholesky";
constexpr char kLower = 'L';

void check_factor(Tile<Real> lower, Index n)
{
    if (lower.rows() != n || lower.columns() != n)
    {
        const std::string reason = "factor of " + text_of(lower.rows()) + " rows and " +
                                   text_of(lower.columns()) + " columns for order " + text_of(n);
        throw Error(ErrorKind::InvalidArgument, kObject, reason);
    }
}

void copy_lower(Tile<const Real> a, Tile<Real> lower)
{
    for (Index j = 0; j < a.columns(); ++j)
    {
        for (Index i = 0; i < a.rows(); ++i)
        {
            lower.at(i, j) = i < j ? 0.0 : a.at(i, j);
        }
    }
}

}

bool cholesky(Tile<const Real> a, Tile<Real> lower)
{
    const Index n = order_of(a, kObject);
    check_factor(lower, n);
    if (!finite_lower(a))
    {
        return false;
    }
    copy_lower(a, lower);
    const Index lda = lower.stride();
    Index info = 0;
    dpotrf_(&kLower, &n, lower.data(), &lda, &info, 1);
    check_arguments(info, "dpotrf", kObject);
    return info == 0;
}

}
