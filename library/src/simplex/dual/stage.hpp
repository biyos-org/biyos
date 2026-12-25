#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "simplex/form/form.hpp"

#include <span>
#include <vector>

namespace biyos::simplex::dual
{

struct Stage
{
    Index phase;
    const Bounds &bounds;
    std::span<const Real> constants;
    Real objective;
};

struct Box
{
    Bounds bounds;
    std::vector<Real> constants;
};

Box box_of(const Form &form, const Tolerances &tolerances);
Stage stage_of(const Box &box) noexcept;
Stage stage_of(const Form &form) noexcept;

}
