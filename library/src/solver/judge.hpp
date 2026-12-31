#pragma once

#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/outcome.hpp"
#include "solver/method.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/root.hpp"

namespace biyos::solver
{

ipm::Outcome outcome_of(ipm::Form &form,
                        ipm::Problem &problem,
                        nlp::Referee &referee,
                        stopping::Policy &policy,
                        const Root &root,
                        const Method &method,
                        const Deadline &deadline,
                        Timing timing);

}
