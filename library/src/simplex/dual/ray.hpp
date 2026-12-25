#pragma once

#include "core/numeric/tolerances.hpp"
#include "simplex/dual/stage.hpp"
#include "simplex/form/form.hpp"

#include <span>

namespace biyos::simplex::dual
{

bool proves(const Stage &stage, std::span<const Noisy> weights) noexcept;
bool recedes(const Form &form, std::span<const Noisy> direction) noexcept;

}
