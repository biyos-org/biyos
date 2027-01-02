#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"

#include <span>

namespace biyos::narrowing
{

struct Terms
{
    std::span<Interval> values;
    std::span<Interval> suffixes;
};

void sum(Interval node, Real constant, std::span<const Real> weights, const Terms &terms) noexcept;
bool idle(Interval node,
          Real constant,
          std::span<const Real> weights,
          std::span<const Interval> values) noexcept;
void product(Interval node, Real constant, const Terms &factors) noexcept;
void quotient(Interval node, std::span<Interval> operands) noexcept;
void maximum(Interval node, std::span<Interval> operands) noexcept;
void minimum(Interval node, std::span<Interval> operands) noexcept;

}
