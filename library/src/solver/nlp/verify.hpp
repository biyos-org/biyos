#pragma once

#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/problem.hpp"
#include "solver/result.hpp"

namespace biyos::solver::nlp
{

stopping::Report verify(ipm::Problem &problem,
                        const Point &point,
                        stopping::Policy &policy,
                        Timing timing);

}
