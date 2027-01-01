#pragma once

#include "core/numbers.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/newton/scaling.hpp"

#include <span>

namespace biyos::ipm::newton
{

void right_side(const Residuals &residuals, Real mu, Scaling &scaling, std::span<Real> b);
void stack(const Iterate &direction, std::span<Real> y);
void stack(const Residuals &residuals, std::span<Real> y);
void unstack(std::span<const Real> y, Iterate &direction);

}
