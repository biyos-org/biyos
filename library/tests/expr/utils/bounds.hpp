#pragma once

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "expr/analysis/intervals/interval.hpp"

#include <gtest/gtest.h>

#include <sstream>
#include <string>

namespace biyos::test
{

constexpr Real kPiUp = 0x1.921fb54442d19p+1;
constexpr Real kHalfPiUp = 0x1.921fb54442d19p+0;

inline std::string interval_text(Interval interval)
{
    if (interval.is_empty())
    {
        return "empty";
    }
    std::ostringstream out;
    out.precision(17);
    out << "[" << interval.lower() << ", " << interval.upper() << "]";
    return out.str();
}

inline testing::AssertionResult holds(Interval found, Real lower, Real upper)
{
    if (!found.is_empty() && found.lower() <= lower && upper <= found.upper())
    {
        return testing::AssertionSuccess();
    }
    const std::string wanted = interval_text(Interval(lower, upper));
    return testing::AssertionFailure() << interval_text(found) << " misses part of " << wanted;
}

inline testing::AssertionResult within(Interval found, Real lower, Real upper)
{
    if (found.is_empty() || (lower <= found.lower() && found.upper() <= upper))
    {
        return testing::AssertionSuccess();
    }
    const std::string bound = interval_text(Interval(lower, upper));
    return testing::AssertionFailure() << interval_text(found) << " leaves " << bound;
}

inline testing::AssertionResult exact(Interval found, Real lower, Real upper)
{
    const testing::AssertionResult held = holds(found, lower, upper);
    return held ? within(found, lower, upper) : held;
}

inline testing::AssertionResult same(Interval found, Interval wanted)
{
    if (identical(found.lower(), wanted.lower()) && identical(found.upper(), wanted.upper()))
    {
        return testing::AssertionSuccess();
    }
    return testing::AssertionFailure()
           << interval_text(found) << " is not " << interval_text(wanted);
}

}
