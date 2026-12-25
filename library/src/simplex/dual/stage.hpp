#pragma once

#include "core/numbers.hpp"
#include "simplex/form/form.hpp"

#include <span>

namespace biyos::simplex::dual
{

struct Stage
{
    const Bounds &bounds;
    std::span<const Real> constants;
    Real objective;
};

Stage stage_of(const Form &form) noexcept;

}
