#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "model/model.hpp"

namespace biyos::propagate
{

Interval interval_of(const Variable &column, Band own, const Tolerances &tolerances) noexcept;
Interval snapped(VariableKind kind, Interval column, const Tolerances &tolerances) noexcept;
bool tightens(VariableKind kind) noexcept;
Real bound_of(VariableKind kind, Real end) noexcept;
Real mark_of(VariableKind kind, Real bound, const Tolerances &tolerances) noexcept;

}
