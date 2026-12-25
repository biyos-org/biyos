#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "relax/envelopes/unary/view.hpp"

namespace biyos::relax
{

struct Touch
{
    Real slope;
    Real at;
};

Real chord(const View &curve, Interval box) noexcept;
Touch lowest_touch(const View &curve, Interval box) noexcept;

}
