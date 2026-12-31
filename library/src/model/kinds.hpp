#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "model/model.hpp"

#include <optional>
#include <span>

namespace biyos
{

struct Box
{
    Real lower;
    Real upper;
};

struct Choices
{
    Offset open;
    Offset levels;
};

struct Fork
{
    Real below;
    Real above;
};

std::optional<Box> hull(VariableKind kind,
                        Real lower,
                        Real upper,
                        Band own,
                        const Tolerances &tolerances) noexcept;
Real clamped(Real value, Box box) noexcept;
bool holds(VariableKind kind, Real value, const Tolerances &tolerances) noexcept;
std::optional<Real> integer_of(VariableKind kind,
                               Real value,
                               const Tolerances &tolerances) noexcept;
bool discrete(VariableKind kind) noexcept;
bool discrete(const Model &model) noexcept;
std::optional<Fork> fork_of(VariableKind kind, Box box, std::optional<Real> value) noexcept;
Offset levels_of(VariableKind kind, Box box) noexcept;
Choices choices_of(const Model &model, std::span<const Real> lower, std::span<const Real> upper);

}
