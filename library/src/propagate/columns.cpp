#include "propagate/columns.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"

#include <optional>

namespace biyos::propagate
{

namespace
{

Interval accepted(Real lower, Real upper, Band own, const Tolerances &tolerances) noexcept
{
    const auto [low, high] = tolerances.accepted(lower, upper, own);
    return {low, high};
}

}

Interval interval_of(const Variable &column, Band own, const Tolerances &tolerances) noexcept
{
    const Interval range = accepted(column.lower, column.upper, own, tolerances);
    switch (column.kind)
    {
    case VariableKind::Continuous:
    case VariableKind::Binary:
    case VariableKind::Integer:
        return snapped(column.kind, range, tolerances);
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        return hull(range, accepted(0.0, 0.0, own, tolerances));
    }
    return Interval::entire();
}

Interval snapped(VariableKind kind, Interval column, const Tolerances &tolerances) noexcept
{
    const std::optional<Box> box =
        hull(kind, column.lower(), column.upper(), kExactBand, tolerances);
    return box ? Interval(box->lower, box->upper) : Interval::empty();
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

}
