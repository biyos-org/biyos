#include "entering.hpp"

#include <span>

namespace biyos::test
{

using linalg::Lu;
using linalg::lu::Update;

Entering column_of(const Basis &basis, Index j)
{
    const Index width = basis.columns.width();
    if (j >= width)
    {
        return Entering{.rows = {j - width}, .values = {linalg::value_of(basis.logical)}};
    }
    const std::span<const Index> rows = basis.columns.column(j);
    const std::size_t first = to_size(basis.columns.starts()[to_size(j)]);
    Entering result;
    for (std::size_t k = 0; k < rows.size(); ++k)
    {
        result.rows.push_back(rows[k]);
        result.values.push_back(basis.values[first + k]);
    }
    return result;
}

Real pivot_of(Lu &lu, Index position, const Entering &a)
{
    std::vector<Real> y(lu.factors().pivots.size(), 0.0);
    y[to_size(position)] = 1.0;
    lu.solve_transposed(y);
    Real pivot = 0.0;
    for (std::size_t k = 0; k < a.rows.size(); ++k)
    {
        pivot += a.values[k] * y[to_size(a.rows[k])];
    }
    return pivot;
}

Update replace_at(Lu &lu, Basis &basis, Index position, Index entering)
{
    const Entering a = column_of(basis, entering);
    const Update update = lu.replace(position, a.column(), pivot_of(lu, position, a));
    if (update == Update::Done)
    {
        basis.chosen[to_size(position)] = entering;
    }
    return update;
}

}
