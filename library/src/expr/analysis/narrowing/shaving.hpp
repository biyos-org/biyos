#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"

#include <algorithm>
#include <concepts>

namespace biyos::narrowing
{

template <std::predicate<Interval> Misses>
Real raised(Interval child, const Misses &misses) noexcept
{
    const Real lower = child.lower();
    Real missed = (std::max)(lower, -kLargest);
    if (!misses(Interval(lower, missed)))
    {
        return lower;
    }
    Real kept = child.upper();
    for (Real middle = halfway(missed, kept); middle > missed; middle = halfway(missed, kept))
    {
        Real &end = misses(Interval(lower, middle)) ? missed : kept;
        end = middle;
    }
    return missed;
}

template <std::predicate<Interval> Misses>
Interval shaved(Interval child, const Misses &misses) noexcept
{
    if (misses(child))
    {
        return Interval::empty();
    }
    const auto mirrored = [&misses](Interval part) { return misses(-part); };
    return {raised(child, misses), -raised(-child, mirrored)};
}

}
