#include "linalg/front/step.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"

#include <algorithm>
#include <cmath>
#include <span>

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

void apply_pivot(Kernel &kernel, Tile<Real> a, Index k, const Diagonal &d, std::span<Real> work)
{
    const auto size = to_index(d.main.size());
    const Index rest = a.rows() - k - size;
    const Tile<Real> panel = a.part(k + size, k, {rest, size});
    const Tile<Real> copy(work, {rest, size}, (std::max)(rest, 1));
    for (Index j = 0; j < size; ++j)
    {
        std::ranges::copy(panel.column(j), copy.column(j).begin());
    }
    kernel.divide_rows(panel, d);
    kernel.schur(a.part(k + size, k + size, {rest, rest}), panel, copy);
}

}
