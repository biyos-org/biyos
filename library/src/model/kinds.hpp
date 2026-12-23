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

std::optional<Box> hull(VariableKind kind,
                        Real lower,
                        Real upper,
                        const Tolerances &tolerances) noexcept;
bool holds(VariableKind kind, Real value, const Tolerances &tolerances) noexcept;

}
