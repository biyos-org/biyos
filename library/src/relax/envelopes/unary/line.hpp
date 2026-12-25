#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "relax/envelopes/unary/view.hpp"

#include <optional>

namespace biyos::relax
{

struct Line
{
    Real slope;
    Real height;
};

std::optional<Line> tangent_under(const View &curve, Interval box, Real at) noexcept;
std::optional<Line> secant_under(const View &curve, Interval box) noexcept;
std::optional<Line> support_under(const View &curve, Interval box) noexcept;

}
