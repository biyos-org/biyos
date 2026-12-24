#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "linalg/factor/factor.hpp"
#include "solver/nlp/bound.hpp"

#include <optional>
#include <vector>

namespace biyos::solver::lp
{

std::optional<std::vector<Real>> corrected(const nlp::Openings &openings,
                                           linalg::LinearSolver &solver,
                                           const Tolerances &tolerances,
                                           const Deadline &deadline,
                                           Timing timing);

}
