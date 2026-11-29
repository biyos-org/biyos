#include "linalg/front/step.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"

#include <cmath>

namespace biyos::linalg
{

namespace
{

bool finite_at(Tile<const Real> a, Index k, Index c) noexcept
{
    for (Index m = k; m < c; ++m)
    {
        if (!std::isfinite(a.at(c, m)))
        {
            return false;
        }
    }
    for (Index m = c; m < a.rows(); ++m)
    {
        if (!std::isfinite(a.at(m, c)))
        {
            return false;
        }
    }
    return true;
}

}

Index nonfinite_of(Tile<const Real> a, Index k, Index p) noexcept
{
    Index count = 0;
    for (Index c = k; c < p; ++c)
    {
        count += finite_at(a, k, c) ? 0 : 1;
    }
    return count;
}

}
