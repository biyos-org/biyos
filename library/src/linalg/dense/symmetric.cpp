#include "linalg/dense/symmetric.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/text/text.hpp"
#include "linalg/dense/tile.hpp"

#include <string>
#include <string_view>

namespace biyos::linalg
{

Index order_of(Tile<const Real> a, std::string_view object)
{
    if (a.rows() != a.columns())
    {
        const std::string reason = "matrix of " + text_of(a.rows()) + " rows and " +
                                   text_of(a.columns()) + " columns is not square";
        throw Error(ErrorKind::InvalidArgument, std::string(object), reason);
    }
    return a.rows();
}

bool finite_lower(Tile<const Real> a) noexcept
{
    for (Index j = 0; j < a.columns(); ++j)
    {
        if (!all_finite(a.column(j).subspan(to_size(j))))
        {
            return false;
        }
    }
    return true;
}

void copy_lower(Tile<const Real> a, Tile<Real> lower) noexcept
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
