#include "model/kinds.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "model/model.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>

namespace biyos
{

namespace
{

constexpr Real kExact = 9007199254740992.0;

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

Offset halvings_of(Real width) noexcept
{
    if (width < 1.0)
    {
        return 0;
    }
    return std::ilogb(std::isfinite(width) ? width : kExact) + 1;
}

void add(Choices &choices, Offset levels) noexcept
{
    if (levels > 0)
    {
        ++choices.open;
        choices.levels += levels;
    }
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

Offset levels_of(VariableKind kind, Box box) noexcept
{
    const Offset halvings = halvings_of(box.upper - box.lower);
    switch (kind)
    {
    case VariableKind::Continuous:
        return 0;
    case VariableKind::Binary:
    case VariableKind::Integer:
        return halvings;
    case VariableKind::SemiContinuous:
        return 1;
    case VariableKind::SemiInteger:
        return 1 + halvings;
    }
    return 0;
}

Choices choices_of(const Model &model, std::span<const Real> lower, std::span<const Real> upper)
{
    const Offset switches = Offset{model.n_indicators()} + model.n_complements();
    Choices choices{.open = switches, .levels = switches};
    for (Index set = 0; set < model.n_special_ordered_sets(); ++set)
    {
        add(choices, halvings_of(static_cast<Real>(model.members(set, set + 1).size())));
    }
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const std::size_t at = to_size(j);
        add(choices, levels_of(model.variable(j).kind, {.lower = lower[at], .upper = upper[at]}));
    }
    return choices;
}

}
