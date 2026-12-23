#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "simplex/form/form.hpp"

#include <span>

namespace biyos::simplex
{

void scale(Form &form, Timing timing);
void unscale(Form &form) noexcept;

void scale_primal(const Form &form, std::span<Real> values);
void unscale_primal(const Form &form, std::span<Real> values);
void scale_dual(const Form &form, std::span<Real> values);
void unscale_dual(const Form &form, std::span<Real> values);

}
