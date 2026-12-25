#include "expr/analysis/narrowing/parts.hpp"

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "expr/analysis/intervals/interval.hpp"

#include <algorithm>
#include <span>

namespace biyos::narrowing
{

namespace
{

Interval signed_cofactor(Interval product, auto factor, Interval child) noexcept
{
    const Interval part = meet(child, product / factor);
    return backed(part, part * factor, product);
}

}

bool apart(Interval left, Interval right) noexcept
{
    return meet(left, right).is_empty();
}

Interval backed(Interval part, Interval image, Interval node) noexcept
{
    return apart(image, node) ? Interval::empty() : part;
}

Interval cofactor(Interval product, Interval factor, Interval child) noexcept
{
    if (!apart(product, kZero) && !apart(factor, kZero))
    {
        return child;
    }
    return hull(signed_cofactor(product, meet(factor, kNonpositive), child),
                signed_cofactor(product, meet(factor, kNonnegative), child));
}

Interval cofactor(Interval product, Real factor, Interval child) noexcept
{
    if (!apart(product, kZero) && is_zero(factor))
    {
        return child;
    }
    return signed_cofactor(product, factor, child);
}

void collapse(std::span<Interval> operands) noexcept
{
    if (std::ranges::any_of(operands, &Interval::is_empty))
    {
        std::ranges::fill(operands, Interval::empty());
    }
}

}
