#include "expr/analysis/narrowing/arithmetic.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/narrowing/parts.hpp"

#include <cstddef>
#include <span>

namespace biyos::narrowing
{

namespace
{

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
        suffix = suffix + Interval::point(weights[k]) * terms.values[k];
    }
    Interval prefix = Interval::point(constant);
    for (std::size_t k = 0; k < weights.size(); ++k)
    {
        const Interval share = node + -(prefix + terms.suffixes[k]);
        terms.values[k] = cofactor(share, Interval::point(weights[k]), terms.values[k]);
        prefix = prefix + Interval::point(weights[k]) * terms.values[k];
    }
    collapse(terms.values);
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
