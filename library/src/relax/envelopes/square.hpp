#pragma once

#include "expr/analysis/intervals/interval.hpp"
#include "relax/envelopes/row.hpp"

namespace biyos::relax
{

Row<1> square_secant(Interval x) noexcept;

}
