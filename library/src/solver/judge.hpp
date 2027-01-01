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

struct Attempt
{
    ipm::Form &form;
    ipm::Problem &problem;
    nlp::Referee &referee;
    ipm::Exit &exit;
    stopping::Policy &policy;
};

ipm::Outcome outcome_of(const Attempt &attempt,
                        const Root &root,
                        const Method &method,
                        const Deadline &deadline,
                        Timing timing);

ipm::Outcome retried(const Attempt &attempt,
                     const Root &root,
                     const Method &method,
                     ipm::Outcome first,
                     const Deadline &deadline,
                     Timing timing);

}
