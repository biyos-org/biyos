#include "expr/analysis/narrowing/arithmetic.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/narrowing/parts.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::narrowing
{

namespace
{

class Slack
{
  public:
    explicit Slack(Real constant) noexcept : total_(constant), size_(std::abs(constant)) {}

    void add(Real first, Real last) noexcept
    {
        if (first <= -kInfinity)
        {
            ++open_;
            reach_ = last;
            return;
        }
        total_ += first;
        size_ += std::abs(first);
        span_ = (std::max)(span_, last - first);
    }

    bool covers(Real side, Offset terms) const noexcept
    {
        if (!std::isfinite(size_))
        {
            return false;
        }
        if (side >= kInfinity || open_ > 1)
        {
            return true;
        }
        const Real need = open_ == 1 ? reach_ : span_;
        const Real magnitude = size_ + std::abs(side) + std::abs(need);
        return side - total_ - Tolerances::rounding(magnitude, 0.0, terms) >= need;
    }

  private:
    Real total_;
    Real size_;
    Real span_ = 0.0;
    Real reach_ = 0.0;
    Offset open_ = 0;
};

void negate(std::span<Interval> operands) noexcept
{
    for (Interval &operand : operands)
    {
        operand = -operand;
    }
}

}

void sum(Interval node, Real constant, std::span<const Real> weights, const Terms &terms) noexcept
{
    Interval suffix = kZero;
    for (std::size_t k = weights.size(); k-- > 0;)
    {
        terms.suffixes[k] = suffix;
        suffix = suffix + terms.values[k] * weights[k];
    }
    Interval prefix = Interval::point(constant);
    for (std::size_t k = 0; k < weights.size(); ++k)
    {
        const Interval share = node + -(prefix + terms.suffixes[k]);
        terms.values[k] = cofactor(share, weights[k], terms.values[k]);
        prefix = prefix + terms.values[k] * weights[k];
    }
    collapse(terms.values);
}

bool idle(Interval node,
          Real constant,
          std::span<const Real> weights,
          std::span<const Interval> values) noexcept
{
    Slack above(constant);
    Slack below(-constant);
    for (std::size_t k = 0; k < weights.size(); ++k)
    {
        const Ends ends = ends_of(values[k], weights[k]);
        const Real first = weights[k] * ends.first;
        const Real last = weights[k] * ends.last;
        above.add(first, last);
        below.add(-last, -first);
    }
    const Offset terms = to_offset(weights.size());
    return !node.is_empty() && above.covers(node.upper(), terms) &&
           below.covers(-node.lower(), terms);
}

void product(Interval node, Real constant, const Terms &factors) noexcept
{
    Interval suffix = Interval::point(1.0);
    for (std::size_t k = factors.values.size(); k-- > 0;)
    {
        factors.suffixes[k] = suffix;
        suffix = suffix * factors.values[k];
    }
    Interval prefix = Interval::point(constant);
    for (std::size_t k = 0; k < factors.values.size(); ++k)
    {
        factors.values[k] = cofactor(node, prefix * factors.suffixes[k], factors.values[k]);
        prefix = prefix * factors.values[k];
    }
    collapse(factors.values);
}

void quotient(Interval node, std::span<Interval> operands) noexcept
{
    Interval &above = operands[0];
    Interval &below = operands[1];
    const Interval ratio = meet(node, above / below);
    above = meet(above, ratio * below);
    below = cofactor(above, ratio, below);
    collapse(operands);
}

void maximum(Interval node, std::span<Interval> operands) noexcept
{
    std::size_t able = 0;
    std::size_t last = 0;
    for (std::size_t k = 0; k < operands.size(); ++k)
    {
        operands[k] = meet(operands[k], {-kInfinity, node.upper()});
        if (operands[k].upper() >= node.lower())
        {
            ++able;
            last = k;
        }
    }
    if (able < 2)
    {
        operands[last] = meet(operands[last], node);
    }
    collapse(operands);
}

void minimum(Interval node, std::span<Interval> operands) noexcept
{
    negate(operands);
    maximum(-node, operands);
    negate(operands);
}

}
