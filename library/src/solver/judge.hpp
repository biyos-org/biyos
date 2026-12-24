#pragma once

#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "model/model.hpp"
#include "solver/nlp/problem.hpp"
#include "solver/nlp/referee.hpp"

#include <optional>

namespace biyos::solver
{

std::optional<ipm::Outcome> judge(const Model &model,
                                  ipm::Form &form,
                                  nlp::Problem &problem,
                                  nlp::Referee &referee,
                                  stopping::Policy &policy,
                                  const Deadline &deadline,
                                  Timing timing);

}
