#include "linalg/front/step.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"

#include <algorithm>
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

void apply_pivot(Kernel &kernel, Tile<Real> a, Index k, const Diagonal &d, Tile<Real> copies)
{
    const auto size = to_index(d.main.size());
    const Index next = k + size;
    const Index rows = a.rows() - next;
    const Index columns = a.columns() - next;
    const Tile<Real> panel = a.part(next, k, {rows, size});
    const Tile<Real> copy = copies.part(next, 0, {rows, size});
    for (Index j = 0; j < size; ++j)
    {
        std::ranges::copy(panel.column(j), copy.column(j).begin());
    }
    kernel.divide_rows(panel, d);
    if (columns > 0)
    {
        kernel.schur(a.part(next, next, {rows, columns}), panel, copy.part(0, 0, {columns, size}));
    }
}

}
