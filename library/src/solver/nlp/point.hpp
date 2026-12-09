#pragma once

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "solver/result.hpp"

#include <span>
#include <vector>

namespace biyos::solver::nlp
{

std::vector<Real> lagrangian(ipm::Problem &problem,
                             std::span<const Real> x,
                             std::span<const Real> rows);
void clamp_into(const ipm::Box &box, std::span<Real> x) noexcept;
Point point_of(const ipm::Form &form, ipm::Problem &problem, const ipm::Iterate &iterate);

}
