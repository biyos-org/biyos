#include "model/kinds.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "model/model.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace biyos
{

namespace
{

Real rounded_up(Real lower, Band own, const Tolerances &tolerances) noexcept
{
    const Real nearest = std::round(lower);
    return unsigned_zero(tolerances.satisfies_lower(nearest, lower, own) ? nearest
                                                                         : std::ceil(lower));
}

Real rounded_down(Real upper, Band own, const Tolerances &tolerances) noexcept
{
    const Real nearest = std::round(upper);
    return unsigned_zero(tolerances.satisfies_upper(nearest, upper, own) ? nearest
                                                                         : std::floor(upper));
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

Real predecessor(Real integer) noexcept
{
    return (std::min)(integer - 1.0, std::nextafter(integer, -kInfinity));
}

std::optional<Fork> forked(Box box, std::optional<Real> value) noexcept
{
    if (box.lower >= box.upper)
    {
        return std::nullopt;
    }
    const Real target = value ? clamped(*value, box) : box.lower / 2.0 + box.upper / 2.0;
    if (!std::isfinite(target))
    {
        return std::nullopt;
    }
    const Real rounded = std::floor(target);
    const Real below = rounded < box.upper ? unsigned_zero(rounded) : predecessor(box.upper);
    const Real above = successor(below);
    if (!std::isfinite(above))
    {
        return std::nullopt;
    }
    return Fork{.below = below, .above = above};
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

Real clamped(Real value, Box box) noexcept
{
    return std::clamp(value, box.lower, box.upper);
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
        return unsigned_zero(std::round(value));
    case VariableKind::Continuous:
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        break;
    }
    return std::nullopt;
}

bool discrete(VariableKind kind) noexcept
{
    switch (kind)
    {
    case VariableKind::Continuous:
        return false;
    case VariableKind::Binary:
    case VariableKind::Integer:
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        return true;
    }
    return true;
}

bool discrete(const Model &model) noexcept
{
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        if (discrete(model.variable(j).kind))
        {
            return true;
        }
    }
    return false;
}

std::optional<Fork> fork_of(VariableKind kind, Box box, std::optional<Real> value) noexcept
{
    switch (kind)
    {
    case VariableKind::Binary:
    case VariableKind::Integer:
        return forked(box, value);
    case VariableKind::Continuous:
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        break;
    }
    return std::nullopt;
}

}
