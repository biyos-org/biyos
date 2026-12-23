#include "core/stopping/convergence/complements.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

namespace
{

bool near(Real value, Real bound, Band own, const Tolerances &tolerances) noexcept
{
    return bounded(bound) && tolerances.satisfies(value, bound, bound, own);
}

Case corner(bool lower, bool upper) noexcept
{
    if (lower && upper)
    {
        return Case::Both;
    }
    return lower ? Case::Lower : Case::Upper;
}

Case nearest(const Couple &couple) noexcept
{
    const Real shifted = couple.a - couple.b;
    if (shifted < couple.lower)
    {
        return Case::Left;
    }
    return shifted > couple.upper ? Case::Right : Case::Middle;
}

Sides sides(const Couple &couple, Real lower, Real upper, Real below, Real above) noexcept
{
    return {.a = {.value = couple.a, .lower = lower, .upper = upper, .own = couple.own},
            .b = {.value = couple.b, .lower = below, .upper = above, .own = couple.own}};
}

}

Case case_of(const Couple &couple, const Tolerances &tolerances) noexcept
{
    const bool lower = near(couple.a, couple.lower, couple.own, tolerances);
    const bool upper = near(couple.a, couple.upper, couple.own, tolerances);
    const bool zero = tolerances.satisfies(couple.b, 0.0, 0.0, couple.own);
    if (zero && (lower || upper))
    {
        return corner(lower, upper);
    }
    if (lower && couple.b > 0.0)
    {
        return Case::Left;
    }
    if (upper && couple.b < 0.0)
    {
        return Case::Right;
    }
    return nearest(couple);
}

Sides sides_of(const Couple &couple, Case at) noexcept
{
    const Real lower = couple.lower;
    const Real upper = couple.upper;
    switch (at)
    {
    case Case::Left:
        return sides(couple, lower, lower, 0.0, kInfinity);
    case Case::Middle:
        return sides(couple, lower, upper, 0.0, 0.0);
    case Case::Right:
        return sides(couple, upper, upper, -kInfinity, 0.0);
    case Case::Lower:
    case Case::Both:
        return sides(couple, lower, lower, 0.0, 0.0);
    case Case::Upper:
        return sides(couple, upper, upper, 0.0, 0.0);
    }
    return {};
}

}
