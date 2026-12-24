#include "state.hpp"

#include "core/numeric/identical.hpp"

#include <algorithm>

namespace biyos::test
{

bool same(std::span<const Real> a, std::span<const Real> b)
{
    return std::ranges::equal(a, b, identical);
}

namespace
{

using linalg::lu::Triangle;

bool same_triangle(const Triangle &a, const Triangle &b)
{
    return a.starts == b.starts && a.indices == b.indices && same(a.values, b.values);
}

}

bool same(const linalg::lu::Factors &a, const linalg::lu::Factors &b)
{
    return a.rows == b.rows && a.positions == b.positions && same(a.pivots, b.pivots) &&
           same_triangle(a.lower, b.lower) && same_triangle(a.upper, b.upper);
}

}
