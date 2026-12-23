#pragma once

#include "core/timing/timer.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/forms/terms.hpp"
#include "linalg/factor/factor.hpp"

#include <span>

namespace biyos::relax
{

Curvature quadratic_curvature(std::span<const QuadraticTerm> terms,
                              linalg::LinearSolver &solver,
                              Timing timing);

}
