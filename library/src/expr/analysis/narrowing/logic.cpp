#include "expr/analysis/narrowing/logic.hpp"

#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/logic.hpp"
#include "expr/analysis/narrowing/parts.hpp"
#include "expr/analysis/narrowing/shaving.hpp"

#include <span>

namespace biyos::narrowing
{

Interval decision(Interval condition) noexcept
{
    return wholes(meet(condition, kUndecided));
}

void comparison(Interval node,
                const Tolerances &tolerances,
                Comparison compare,
                std::span<Interval> operands) noexcept
{
    Interval &a = operands[0];
    Interval &b = operands[1];
    a = shaved(a, [&](Interval part) { return apart(compare(tolerances, part, b), node); });
    b = shaved(b, [&](Interval part) { return apart(compare(tolerances, a, part), node); });
}

void branches(Interval node, std::span<Interval> operands) noexcept
{
    const Interval then = meet(node, operands[1]);
    const Interval otherwise = meet(node, operands[2]);
    const Interval possible(otherwise.is_empty() ? 1.0 : 0.0, then.is_empty() ? 0.0 : 1.0);
    const Interval condition = decision(meet(operands[0], possible));
    operands[0] = condition;
    if (condition.lower() > 0.0)
    {
        operands[1] = then;
    }
    if (condition.upper() <= 0.0)
    {
        operands[2] = otherwise;
    }
}

}
