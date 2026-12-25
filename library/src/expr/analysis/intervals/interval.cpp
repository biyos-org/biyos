#include "expr/analysis/intervals/interval.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/zero.hpp"
#include "expr/analysis/intervals/rounding.hpp"

#include <algorithm>
#include <cmath>

namespace biyos
{

namespace
{
using Bound = Real (*)(Real, Real) noexcept;

Real sum_down(Real left, Real right) noexcept
{
    if (is_zero(left) || is_zero(right))
    {
        return left + right;
    }
    return round_down(left + right);
}

Real sum_up(Real left, Real right) noexcept
{
    if (is_zero(left) || is_zero(right))
    {
        return left + right;
    }
    return round_up(left + right);
}

bool is_unit(Real value) noexcept
{
    return identical(std::fabs(value), 1.0);
}

Real product_down(Real left, Real right) noexcept
{
    if (is_zero(left) || is_zero(right))
    {
        return 0.0;
    }
    if (is_unit(left) || is_unit(right))
    {
        return left * right;
    }
    return round_down(left * right);
}

Real product_up(Real left, Real right) noexcept
{
    if (is_zero(left) || is_zero(right))
    {
        return 0.0;
    }
    if (is_unit(left) || is_unit(right))
    {
        return left * right;
    }
    return round_up(left * right);
}

Real quotient_down(Real left, Real right) noexcept
{
    if (is_zero(left))
    {
        return 0.0;
    }
    if (is_unit(right))
    {
        return left / right;
    }
    return round_down(left / right);
}

Real quotient_up(Real left, Real right) noexcept
{
    if (is_zero(left))
    {
        return 0.0;
    }
    if (is_unit(right))
    {
        return left / right;
    }
    return round_up(left / right);
}

Real lowest(Interval left, Interval right, Bound bound) noexcept
{
    const Real first =
        std::fmin(bound(left.lower(), right.lower()), bound(left.lower(), right.upper()));
    const Real last =
        std::fmin(bound(left.upper(), right.lower()), bound(left.upper(), right.upper()));
    return std::fmin(first, last);
}

Real highest(Interval left, Interval right, Bound bound) noexcept
{
    const Real first =
        std::fmax(bound(left.lower(), right.lower()), bound(left.lower(), right.upper()));
    const Real last =
        std::fmax(bound(left.upper(), right.lower()), bound(left.upper(), right.upper()));
    return std::fmax(first, last);
}

bool is_subnormal(Real value) noexcept
{
    return std::fpclassify(value) == FP_SUBNORMAL;
}

bool settled(Interval ends) noexcept
{
    return !is_subnormal(ends.lower()) && !is_subnormal(ends.upper());
}

Interval ends_of(Interval left, Real right, Bound down, Bound up) noexcept
{
    const bool rising = right > 0.0;
    const Real first = rising ? left.lower() : left.upper();
    const Real last = rising ? left.upper() : left.lower();
    return {down(first, right), up(last, right)};
}

bool straddles(Interval value) noexcept
{
    return value.lower() < 0.0 && value.upper() > 0.0;
}

Interval ray(Interval left, Interval right) noexcept
{
    const bool positive = !(left.lower() < 0.0);
    if (right.upper() > 0.0)
    {
        return positive ? Interval(quotient_down(left.lower(), right.upper()), kInfinity)
                        : Interval(-kInfinity, quotient_up(left.upper(), right.upper()));
    }
    return positive ? Interval(-kInfinity, quotient_up(left.lower(), right.lower()))
                    : Interval(quotient_down(left.upper(), right.lower()), kInfinity);
}

bool is_even(Real whole) noexcept
{
    return is_zero(std::fmod(whole, 2.0));
}

}

bool is_finite(Interval value) noexcept
{
    return std::isfinite(value.lower()) && std::isfinite(value.upper());
}

bool is_zero_point(Interval value) noexcept
{
    return is_zero(value.lower()) && is_zero(value.upper());
}

Interval operator+(Interval left, Interval right) noexcept
{
    if (left.is_empty() || right.is_empty())
    {
        return Interval::empty();
    }
    return {sum_down(left.lower(), right.lower()), sum_up(left.upper(), right.upper())};
}

Interval operator-(Interval value) noexcept
{
    return {-value.upper(), -value.lower()};
}

Interval operator-(Interval left, Interval right) noexcept
{
    return left + -right;
}

Interval operator*(Interval left, Interval right) noexcept
{
    if (left.is_empty() || right.is_empty())
    {
        return Interval::empty();
    }
    return {lowest(left, right, product_down), highest(left, right, product_up)};
}

Interval operator*(Interval left, Real right) noexcept
{
    const Interval point = Interval::point(right);
    if (left.is_empty() || point.is_empty())
    {
        return Interval::empty();
    }
    const Interval ends = ends_of(left, right, product_down, product_up);
    return settled(ends) ? ends : point * left;
}

Interval operator/(Interval left, Interval right) noexcept
{
    if (left.is_empty() || right.is_empty() || is_zero_point(right))
    {
        return Interval::empty();
    }
    if (right.lower() > 0.0 || right.upper() < 0.0)
    {
        return {lowest(left, right, quotient_down), highest(left, right, quotient_up)};
    }
    if (is_zero_point(left))
    {
        return {0.0, 0.0};
    }
    if (straddles(left) || straddles(right))
    {
        return Interval::entire();
    }
    return ray(left, right);
}

Interval operator/(Interval left, Real right) noexcept
{
    const Interval point = Interval::point(right);
    if (left.is_empty() || point.is_empty() || is_zero(right))
    {
        return Interval::empty();
    }
    const Interval ends = ends_of(left, right, quotient_down, quotient_up);
    return settled(ends) ? ends : left / point;
}

Interval hull(Interval left, Interval right) noexcept
{
    if (left.is_empty())
    {
        return right;
    }
    if (right.is_empty())
    {
        return left;
    }
    return {(std::min)(left.lower(), right.lower()), (std::max)(left.upper(), right.upper())};
}

Interval meet(Interval left, Interval right) noexcept
{
    if (left.is_empty() || right.is_empty())
    {
        return Interval::empty();
    }
    return {(std::max)(left.lower(), right.lower()), (std::min)(left.upper(), right.upper())};
}

Interval maximum(Interval left, Interval right) noexcept
{
    if (left.is_empty() || right.is_empty())
    {
        return Interval::empty();
    }
    return {(std::max)(left.lower(), right.lower()), (std::max)(left.upper(), right.upper())};
}

Interval minimum(Interval left, Interval right) noexcept
{
    if (left.is_empty() || right.is_empty())
    {
        return Interval::empty();
    }
    return {(std::min)(left.lower(), right.lower()), (std::min)(left.upper(), right.upper())};
}

Interval abs(Interval value) noexcept
{
    if (value.is_empty() || value.lower() >= 0.0)
    {
        return value;
    }
    if (value.upper() <= 0.0)
    {
        return -value;
    }
    return {0.0, (std::max)(-value.lower(), value.upper())};
}

Interval signs(Interval value, Real root) noexcept
{
    const Real lower = value.lower() >= root ? 0.0 : -kInfinity;
    const Real upper = value.upper() <= root ? 0.0 : kInfinity;
    return {lower, upper};
}

Interval wholes(Interval value) noexcept
{
    return {std::ceil(value.lower()), std::floor(value.upper())};
}

bool has_even(Interval whole) noexcept
{
    return whole.lower() < whole.upper() || is_even(whole.lower());
}

bool has_odd(Interval whole) noexcept
{
    return whole.lower() < whole.upper() || !is_even(whole.lower());
}

}
