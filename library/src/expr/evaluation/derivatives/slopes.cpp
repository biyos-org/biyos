#include "expr/evaluation/derivatives/slopes.hpp"

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/powers.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "expr/graph/node.hpp"

namespace biyos
{

namespace
{

Interval lowered(Real exponent) noexcept
{
    const Interval point = Interval::point(exponent);
    const Interval rest = point - Interval::point(1.0);
    return wholes(point).is_empty() ? rest : wholes(rest);
}

}

Interval Arithmetic<Interval>::rounded(Real value) noexcept
{
    return {round_down(value), round_up(value)};
}

Interval Arithmetic<Interval>::sign(Interval value) noexcept
{
    if (value.is_empty())
    {
        return value;
    }
    return {Arithmetic<Real>::sign(value.lower()), Arithmetic<Real>::sign(value.upper())};
}

Interval Arithmetic<Interval>::lowered_power(Interval base, Real exponent) noexcept
{
    return power(base, lowered(exponent));
}

Interval slope_over(Operator op, Real constant, Interval value, Interval result) noexcept
{
    return result.is_empty() ? result : slope_of(op, constant, value, result);
}

}
