#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "model/model.hpp"

#include <optional>

namespace biyos
{

struct Box
{
    Real lower;
    Real upper;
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
bool holds(VariableKind kind, Real value, const Tolerances &tolerances) noexcept;
std::optional<Real> integer_of(VariableKind kind,
                               Real value,
                               const Tolerances &tolerances) noexcept;
std::optional<Fork> fork_of(VariableKind kind, Real value, const Tolerances &tolerances) noexcept;
std::optional<Fork> halves_of(VariableKind kind, Real lower, Real upper) noexcept;

}
