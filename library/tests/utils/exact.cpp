#include "exact.hpp"

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"

#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace
{

using biyos::is_zero;
using biyos::Real;

Real rounding_error(Real left, Real right, Real sum)
{
    const Real seen = sum - left;
    return (left - (sum - seen)) + (right - seen);
}

void add(std::vector<Real> &parts, Real value)
{
    std::size_t kept = 0;
    for (const Real part : parts)
    {
        const Real sum = value + part;
        const Real error = rounding_error(value, part, sum);
        value = sum;
        if (!is_zero(error))
        {
            parts[kept++] = error;
        }
    }
    parts.resize(kept);
    if (!is_zero(value))
    {
        parts.push_back(value);
    }
}

}

int biyos::test::exact_sign(std::span<const Term> sum)
{
    std::vector<Real> parts;
    for (const auto [left, right] : sum)
    {
        const Real product = left * right;
        add(parts, std::fma(left, right, -product));
        add(parts, product);
    }
    if (parts.empty())
    {
        return 0;
    }
    return parts.back() > 0.0 ? 1 : -1;
}
