#include "propagate/columns.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "model/model.hpp"

#include <algorithm>
#include <cmath>

namespace biyos::propagate
{

namespace
{

bool integer(VariableKind kind) noexcept
{
    switch (kind)
    {
    case VariableKind::Binary:
    case VariableKind::Integer:
        return true;
    case VariableKind::Continuous:
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        return false;
    }
    return false;
}

Interval accepted(Real lower, Real upper, Band own, const Tolerances &tolerances) noexcept
{
    const auto [low, high] = tolerances.accepted(lower, upper, own);
    return {low, high};
}

Interval integral(Interval column, const Tolerances &tolerances) noexcept
{
    const auto [low, high] = tolerances.integral(column.lower(), column.upper());
    return {low, high};
}

}

Interval interval_of(const Variable &column, Band own, const Tolerances &tolerances) noexcept
{
    const Variable range = widest(column.kind);
    const Real lower = (std::max)(column.lower, range.lower);
    const Real upper = (std::min)(column.upper, range.upper);
    switch (column.kind)
    {
    case VariableKind::Continuous:
        return accepted(lower, upper, own, tolerances);
    case VariableKind::Binary:
    case VariableKind::Integer:
        return integral(accepted(lower, upper, own, tolerances), tolerances);
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        return hull(accepted(lower, upper, own, tolerances), accepted(0.0, 0.0, own, tolerances));
    }
    return Interval::entire();
}

Interval snapped(VariableKind kind, Interval column, const Tolerances &tolerances) noexcept
{
    return integer(kind) ? integral(column, tolerances) : column;
}

bool tightens(VariableKind kind) noexcept
{
    switch (kind)
    {
    case VariableKind::Continuous:
    case VariableKind::Binary:
    case VariableKind::Integer:
        return true;
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        return false;
    }
    return false;
}

Real bound_of(VariableKind kind, Real end) noexcept
{
    return integer(kind) ? std::round(end) + 0.0 : end;
}

Real mark_of(VariableKind kind, Real bound, const Tolerances &tolerances) noexcept
{
    return integer(kind) && tolerances.is_integral(bound) ? std::round(bound) : bound;
}

}
