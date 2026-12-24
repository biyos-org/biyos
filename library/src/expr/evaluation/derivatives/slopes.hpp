#pragma once

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "expr/analysis/intervals/elementary.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/periodic.hpp"
#include "expr/graph/node.hpp"

#include <cmath>
#include <limits>
#include <numbers>

namespace biyos
{

template <typename Number> struct Arithmetic;

template <> struct Arithmetic<Real>
{
    static constexpr Real exact(Real value) noexcept { return value; }

    static constexpr Real rounded(Real value) noexcept { return value; }

    static constexpr Real unknown() noexcept { return std::numeric_limits<Real>::quiet_NaN(); }

    static constexpr Real sign(Real value) noexcept { return value < 0.0 ? -1.0 : 1.0; }

    static Real lowered_power(Real base, Real exponent) noexcept
    {
        return std::pow(base, exponent - 1.0);
    }
};

template <> struct Arithmetic<Interval>
{
    static constexpr Interval exact(Real value) noexcept { return Interval::point(value); }

    static constexpr Interval unknown() noexcept { return Interval::entire(); }

    static Interval rounded(Real value) noexcept;
    static Interval sign(Interval value) noexcept;
    static Interval lowered_power(Interval base, Real exponent) noexcept;
};

template <typename Number> Number unsigned_zero(Number value) noexcept
{
    return value + Arithmetic<Number>::exact(0.0);
}

template <typename Number> Number reciprocal(Number value) noexcept
{
    return Arithmetic<Number>::exact(1.0) / value;
}

template <typename Number> Number power_slope(Real exponent, Number base) noexcept
{
    if (is_zero(exponent))
    {
        return Arithmetic<Number>::exact(0.0);
    }
    return Arithmetic<Number>::exact(exponent) * Arithmetic<Number>::lowered_power(base, exponent);
}

template <typename Number> Number sqrt_slope(Number root) noexcept
{
    return Arithmetic<Number>::exact(0.5) / unsigned_zero(root);
}

template <typename Number> Number tan_slope(Number tangent) noexcept
{
    return Arithmetic<Number>::exact(1.0) + tangent * tangent;
}

template <typename Number> Number asin_slope(Number value) noexcept
{
    using std::sqrt;
    const Number one = Arithmetic<Number>::exact(1.0);
    return reciprocal(sqrt((one - value) * (one + value)));
}

template <typename Number> Number atan_slope(Number value) noexcept
{
    return reciprocal(Arithmetic<Number>::exact(1.0) + value * value);
}

template <typename Number> Number tanh_slope(Number value) noexcept
{
    using std::abs;
    using std::exp;
    const Number one = Arithmetic<Number>::exact(1.0);
    const Number decay = exp(Arithmetic<Number>::exact(-2.0) * abs(value));
    return Arithmetic<Number>::exact(4.0) * decay / ((one + decay) * (one + decay));
}

template <typename Number> Number asinh_slope(Number value) noexcept
{
    using std::hypot;
    return reciprocal(hypot(value, Arithmetic<Number>::exact(1.0)));
}

template <typename Number> Number acosh_slope(Number value) noexcept
{
    using std::sqrt;
    const Number one = Arithmetic<Number>::exact(1.0);
    return reciprocal(sqrt(value - one) * sqrt(value + one));
}

template <typename Number> Number atanh_slope(Number value) noexcept
{
    const Number one = Arithmetic<Number>::exact(1.0);
    return reciprocal((one - value) * (one + value));
}

template <typename Number> Number entropy_slope(Number value) noexcept
{
    using std::log;
    return log(value) + Arithmetic<Number>::exact(1.0);
}

template <typename Number> Number erf_slope(Number value) noexcept
{
    using std::exp;
    constexpr Real kScale = 2.0 * std::numbers::inv_sqrtpi_v<Real>;
    return Arithmetic<Number>::rounded(kScale) * exp(-value * value);
}

template <typename Number>
Number slope_of(Operator op, Real constant, Number value, Number result) noexcept
{
    using std::abs;
    using std::cos;
    using std::cosh;
    using std::sin;
    using std::sinh;
    switch (op)
    {
    case Operator::Negation:
        return Arithmetic<Number>::exact(-1.0);
    case Operator::ConstantPower:
        return power_slope(constant, unsigned_zero(value));
    case Operator::Exp:
        return result;
    case Operator::Log:
        return reciprocal(unsigned_zero(value));
    case Operator::Sqrt:
        return sqrt_slope(result);
    case Operator::Sin:
        return cos(value);
    case Operator::Cos:
        return -sin(value);
    case Operator::Tan:
        return tan_slope(result);
    case Operator::Abs:
        return Arithmetic<Number>::sign(value);
    case Operator::Asin:
        return asin_slope(value);
    case Operator::Acos:
        return -asin_slope(value);
    case Operator::Atan:
        return atan_slope(value);
    case Operator::Sinh:
        return cosh(value);
    case Operator::Cosh:
        return sinh(value);
    case Operator::Tanh:
        return tanh_slope(value);
    case Operator::Asinh:
        return asinh_slope(value);
    case Operator::Acosh:
        return acosh_slope(value);
    case Operator::Atanh:
        return atanh_slope(value);
    case Operator::Entropy:
        return entropy_slope(value);
    case Operator::SignPower:
        return Arithmetic<Number>::exact(constant) *
               Arithmetic<Number>::lowered_power(abs(value), constant);
    case Operator::Erf:
        return erf_slope(value);
    case Operator::Constant:
    case Operator::Variable:
    case Operator::Sum:
    case Operator::Product:
    case Operator::Division:
    case Operator::Power:
    case Operator::Max:
    case Operator::Min:
    case Operator::PiecewiseLinear:
    case Operator::Atan2:
    case Operator::LessEqual:
    case Operator::GreaterEqual:
    case Operator::Equal:
    case Operator::Less:
    case Operator::Greater:
    case Operator::NotEqual:
    case Operator::And:
    case Operator::Or:
    case Operator::Not:
    case Operator::If:
        break;
    }
    return Arithmetic<Number>::unknown();
}

Interval slope_over(Operator op, Real constant, Interval value, Interval result) noexcept;

}
