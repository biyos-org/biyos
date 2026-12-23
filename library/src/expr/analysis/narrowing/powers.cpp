#include "expr/analysis/narrowing/powers.hpp"

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/powers.hpp"
#include "expr/analysis/narrowing/parts.hpp"
#include "expr/analysis/narrowing/shaving.hpp"

#include <span>

namespace biyos::narrowing
{

namespace
{

constexpr Interval kOne = Interval::point(1.0);

Interval signed_root(Interval value, Interval exponent, Interval base) noexcept
{
    const Interval part = meet(base, biyos::power(value, kOne / exponent));
    return backed(part, biyos::power(part, exponent), value);
}

Interval root(Interval node, Interval exponent, Interval base) noexcept
{
    const Interval inside = meet(base, kNonnegative);
    const Interval value = meet(node, kNonnegative);
    if (!apart(exponent, kZero) && !apart(value, kOne))
    {
        return inside;
    }
    return hull(signed_root(value, meet(exponent, kNonnegative), inside),
                signed_root(value, meet(exponent, kNonpositive), inside));
}

Interval base_of(Interval node, Interval exponent, Interval base) noexcept
{
    const Interval whole = wholes(exponent);
    const Interval positive = root(node, exponent, base);
    const Interval even = has_even(whole) ? root(node, whole, -base) : Interval::empty();
    const Interval odd = has_odd(whole) ? root(-node, whole, -base) : Interval::empty();
    return hull(positive, -hull(even, odd));
}

}

Interval constant_power(Interval node, Real exponent, Interval base) noexcept
{
    const Interval index = Interval::point(exponent);
    return base_of(meet(node, biyos::power(base, index)), index, base);
}

Interval sign_power(Interval node, Real exponent, Interval base) noexcept
{
    const Interval index = Interval::point(exponent);
    const Interval value = meet(node, biyos::sign_power(base, exponent));
    return hull(root(value, index, base), -root(-value, index, -base));
}

void power(Interval node, std::span<Interval> operands) noexcept
{
    Interval &base = operands[0];
    Interval &exponent = operands[1];
    const Interval value = meet(node, biyos::power(base, exponent));
    base = base_of(value, exponent, base);
    const auto misses = [&](Interval part) { return apart(biyos::power(base, part), value); };
    exponent = shaved(exponent, misses);
    collapse(operands);
}

}
