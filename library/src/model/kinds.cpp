#include "model/kinds.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "model/model.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace biyos
{

namespace
{

Real signless(Real value) noexcept
{
    return value + 0.0;
}

Real rounded_up(Real lower, Band own, const Tolerances &tolerances) noexcept
{
    const Real nearest = std::round(lower);
    return signless(tolerances.satisfies_lower(nearest, lower, own) ? nearest : std::ceil(lower));
}

Real rounded_down(Real upper, Band own, const Tolerances &tolerances) noexcept
{
    const Real nearest = std::round(upper);
    return signless(tolerances.satisfies_upper(nearest, upper, own) ? nearest : std::floor(upper));
}

std::optional<Box> integers(Real lower, Real upper, Band own, const Tolerances &tolerances) noexcept
{
    const Box box{.lower = rounded_up(lower, own, tolerances),
                  .upper = rounded_down(upper, own, tolerances)};
    if (box.lower > box.upper)
    {
        return std::nullopt;
    }
    return box;
}

bool within(VariableKind kind, Real value) noexcept
{
    const Variable range = widest(kind);
    return value >= range.lower && value <= range.upper;
}

Real successor(Real integer) noexcept
{
    return (std::max)(integer + 1.0, std::nextafter(integer, kInfinity));
}

std::optional<Fork> halves(Real lower, Real upper) noexcept
{
    if (!std::isfinite(lower) || !std::isfinite(upper) || lower >= upper)
    {
        return std::nullopt;
    }
    const Real middle = std::floor(lower / 2.0 + upper / 2.0);
    const Real below = middle < upper ? middle : lower;
    return Fork{.below = below, .above = successor(below)};
}

}

std::optional<Box> hull(VariableKind kind,
                        Real lower,
                        Real upper,
                        Band own,
                        const Tolerances &tolerances) noexcept
{
    const Variable range = widest(kind);
    switch (kind)
    {
    case VariableKind::Binary:
    case VariableKind::Integer:
        return integers((std::max)(lower, range.lower),
                        (std::min)(upper, range.upper),
                        own,
                        tolerances);
    case VariableKind::Continuous:
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        break;
    }
    return Box{.lower = lower, .upper = upper};
}

bool holds(VariableKind kind, Real value, const Tolerances &tolerances) noexcept
{
    switch (kind)
    {
    case VariableKind::Continuous:
        return true;
    case VariableKind::Binary:
    case VariableKind::Integer:
        return tolerances.is_integral(value) && within(kind, std::round(value));
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        return false;
    }
    return false;
}

std::optional<Real> integer_of(VariableKind kind, Real value, const Tolerances &tolerances) noexcept
{
    switch (kind)
    {
    case VariableKind::Binary:
    case VariableKind::Integer:
        if (!holds(kind, value, tolerances))
        {
            return std::nullopt;
        }
        return signless(std::round(value));
    case VariableKind::Continuous:
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        break;
    }
    return std::nullopt;
}

std::optional<Fork> fork_of(VariableKind kind, Real value, const Tolerances &tolerances) noexcept
{
    switch (kind)
    {
    case VariableKind::Binary:
    case VariableKind::Integer:
        if (!std::isfinite(value) || !within(kind, value) || tolerances.is_integral(value))
        {
            return std::nullopt;
        }
        return Fork{.below = signless(std::floor(value)), .above = signless(std::ceil(value))};
    case VariableKind::Continuous:
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        break;
    }
    return std::nullopt;
}

std::optional<Fork> halves_of(VariableKind kind, Real lower, Real upper) noexcept
{
    switch (kind)
    {
    case VariableKind::Binary:
    case VariableKind::Integer:
        return halves(lower, upper);
    case VariableKind::Continuous:
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        break;
    }
    return std::nullopt;
}

}
