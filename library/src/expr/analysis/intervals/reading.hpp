#pragma once

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"

#include <cmath>

namespace biyos
{

enum class Reading
{
    Exact,
    Typed,
};

inline bool rounded(Real value, Reading reading) noexcept
{
    return reading == Reading::Typed && std::isfinite(value) && !is_zero(value);
}

inline Real read_down(Real value, Reading reading) noexcept
{
    return rounded(value, reading) ? round_down(value) : value;
}

inline Real read_up(Real value, Reading reading) noexcept
{
    return rounded(value, reading) ? round_up(value) : value;
}

inline Interval read(Real value, Reading reading) noexcept
{
    return {read_down(value, reading), read_up(value, reading)};
}

inline Interval scaled(Interval value, Real factor, Reading reading) noexcept
{
    return rounded(factor, reading) ? read(factor, reading) * value : value * factor;
}

}
