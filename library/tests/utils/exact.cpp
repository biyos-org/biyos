#include "exact.hpp"

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"

#include <cmath>
#include <cstddef>
#include <numeric>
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

namespace biyos::test
{

Exact::Exact(Real value)
{
    add(parts_, value);
}

Exact &Exact::operator+=(const Exact &other)
{
    for (const Real part : other.parts_)
    {
        add(parts_, part);
    }
    return *this;
}

Exact operator*(const Exact &left, const Exact &right)
{
    Exact result;
    for (const Real a : left.parts_)
    {
        for (const Real b : right.parts_)
        {
            const Real product = a * b;
            add(result.parts_, std::fma(a, b, -product));
            add(result.parts_, product);
        }
    }
    return result;
}

int Exact::sign() const noexcept
{
    if (parts_.empty())
    {
        return 0;
    }
    return parts_.back() > 0.0 ? 1 : -1;
}

Real Exact::value() const noexcept
{
    return std::accumulate(parts_.begin(), parts_.end(), 0.0);
}

Exact exact_sum(std::span<const Term> sum)
{
    Exact total;
    for (const auto [left, right] : sum)
    {
        total += Exact(left) * Exact(right);
    }
    return total;
}

int exact_sign(std::span<const Term> sum)
{
    return exact_sum(sum).sign();
}

}
