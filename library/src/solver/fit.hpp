#pragma once

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "model/model.hpp"
#include "solver/nlp/build/problem.hpp"

#include <span>

namespace biyos::solver
{

Fit fit_of(const nlp::Problem &problem,
           const Model &model,
           std::span<const Real> x,
           const Tolerances &tolerances,
           Timing timing);

}
